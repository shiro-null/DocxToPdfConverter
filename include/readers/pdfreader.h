#include <iostream>
#include <filesystem>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <sstream>
#include <array>
#include <chrono>
#include <optional>
#include <memory>
#include <podofo/podofo.h>
#include "../../include/readers/PdfReader.h"

#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#else
  #include <unistd.h>
  #include <sys/wait.h>
  #include <sys/select.h>
  #include <signal.h>
  #include <fcntl.h>
  #include <cerrno>
#endif

namespace fs = std::filesystem;

namespace {

// ---------------------------------------------------------------------------
// Text helpers
// ---------------------------------------------------------------------------

std::string trim_copy(const std::string& input) {
    const auto begin = std::find_if_not(input.begin(), input.end(), [](unsigned char c) {
        return std::isspace(c) != 0;
    });
    if (begin == input.end()) {
        return {};
    }

    const auto end = std::find_if_not(input.rbegin(), input.rend(), [](unsigned char c) {
        return std::isspace(c) != 0;
    }).base();
    return std::string(begin, end);
}

std::string normalize_text(const std::string& input, bool preserve_layout) {
    std::string crlf_normalized;
    crlf_normalized.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '\r') {
            if (i + 1 < input.size() && input[i + 1] == '\n') {
                continue;
            }
            crlf_normalized.push_back('\n');
            continue;
        }
        crlf_normalized.push_back(input[i]);
    }

    if (preserve_layout) {
        std::istringstream stream(crlf_normalized);
        std::string line;
        std::string result;
        int consecutive_blank_lines = 0;

        while (std::getline(stream, line)) {
            const auto last = std::find_if_not(line.rbegin(), line.rend(), [](unsigned char c) {
                return std::isspace(c) != 0;
            }).base();
            line.erase(last, line.end());

            if (line.empty()) {
                ++consecutive_blank_lines;
                if (consecutive_blank_lines > 2) {
                    continue;
                }
            } else {
                consecutive_blank_lines = 0;
            }

            result += line;
            result.push_back('\n');
        }
        return trim_copy(result);
    }

    std::string result;
    result.reserve(crlf_normalized.size());
    bool previous_was_space = false;

    for (unsigned char c : crlf_normalized) {
        if (c == '\n') {
            if (result.size() >= 2 && result.back() == '\n' && result[result.size() - 2] == '\n') {
                continue;
            }
            result.push_back('\n');
            previous_was_space = true;
            continue;
        }
        if (std::isspace(c) != 0) {
            if (!result.empty() && !previous_was_space && result.back() != '\n') {
                result.push_back(' ');
                previous_was_space = true;
            }
            continue;
        }
        result.push_back(static_cast<char>(c));
        previous_was_space = false;
    }

    return trim_copy(result);
}

// ---------------------------------------------------------------------------
// Executable lookup
// ---------------------------------------------------------------------------

std::string find_executable(const std::vector<std::string>& names) {
    const char* path_value = std::getenv("PATH");
    if (path_value == nullptr) {
        return {};
    }

#ifdef _WIN32
    constexpr char path_delimiter = ';';
#else
    constexpr char path_delimiter = ':';
#endif

    std::stringstream path_stream(path_value);
    std::string path_entry;
    while (std::getline(path_stream, path_entry, path_delimiter)) {
        for (const auto& name : names) {
            fs::path candidate = fs::path(path_entry) / name;
            std::error_code ec;
            if (fs::exists(candidate, ec) && fs::is_regular_file(candidate, ec)) {
                return candidate.string();
            }
        }
    }
    return {};
}

// ---------------------------------------------------------------------------
// Process execution
// ---------------------------------------------------------------------------

struct ProcessResult {
    std::string stdout_text;
    int exit_code = -1;
    bool timed_out = false;
    bool launched = false;
};

#if !defined(_WIN32)

ProcessResult run_process_capture_stdout(const std::string& exe_path,
                                          const std::vector<std::string>& args,
                                          int timeout_seconds) {
    ProcessResult result;

    int stdout_pipe[2];
    if (pipe(stdout_pipe) != 0) {
        return result;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(stdout_pipe[0]);
        close(stdout_pipe[1]);
        return result;
    }

    if (pid == 0) {
        dup2(stdout_pipe[1], STDOUT_FILENO);
        close(stdout_pipe[0]);
        close(stdout_pipe[1]);

        int dev_null = open("/dev/null", O_WRONLY);
        if (dev_null >= 0) {
            dup2(dev_null, STDERR_FILENO);
            close(dev_null);
        }

        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(exe_path.c_str()));
        for (const auto& a : args) {
            argv.push_back(const_cast<char*>(a.c_str()));
        }
        argv.push_back(nullptr);

        execvp(exe_path.c_str(), argv.data());
        _exit(127);
    }

    result.launched = true;
    close(stdout_pipe[1]);

    int flags = fcntl(stdout_pipe[0], F_GETFL, 0);
    fcntl(stdout_pipe[0], F_SETFL, flags | O_NONBLOCK);

    const auto start_time = std::chrono::steady_clock::now();
    bool child_exited = false;
    int status = 0;

    while (true) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(stdout_pipe[0], &read_fds);

        struct timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = 50 * 1000; // Giảm xuống 50ms để đọc phản hồi nhanh hơn

        int sel = select(stdout_pipe[0] + 1, &read_fds, nullptr, nullptr, &tv);
        if (sel > 0 && FD_ISSET(stdout_pipe[0], &read_fds)) {
            char buffer[4096];
            ssize_t n = read(stdout_pipe[0], buffer, sizeof(buffer));
            if (n > 0) {
                result.stdout_text.append(buffer, static_cast<size_t>(n));
            }
        }

        pid_t wait_ret = waitpid(pid, &status, WNOHANG);
        if (wait_ret == pid) {
            child_exited = true;
        }

        const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - start_time).count();

        if (child_exited) {
            char buffer[4096];
            ssize_t n;
            while ((n = read(stdout_pipe[0], buffer, sizeof(buffer))) > 0) {
                result.stdout_text.append(buffer, static_cast<size_t>(n));
            }
            break;
        }

        if (elapsed >= timeout_seconds) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            result.timed_out = true;
            break;
        }
    }

    close(stdout_pipe[0]);

    if (!result.timed_out) {
        if (WIFEXITED(status)) {
            result.exit_code = WEXITSTATUS(status);
        } else {
            result.exit_code = -1;
        }
    }

    return result;
}

#else // _WIN32

// RAII Guard cho Windows HANDLE
struct ScopedHandle {
    HANDLE handle = nullptr;
    ScopedHandle(HANDLE h = nullptr) : handle(h) {}
    ~ScopedHandle() { if (handle && handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;
    ScopedHandle(ScopedHandle&& o) noexcept : handle(o.handle) { o.handle = nullptr; }
    ScopedHandle& operator=(ScopedHandle&& o) noexcept {
        if (this != &o) {
            if (handle && handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
            handle = o.handle;
            o.handle = nullptr;
        }
        return *this;
    }
};

std::wstring utf8_to_wide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int size_needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), nullptr, 0);
    std::wstring result(size_needed, 0);
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), result.data(), size_needed);
    return result;
}

std::wstring quote_windows_argument(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        return arg;
    }

    std::wstring result = L"\"";
    for (auto it = arg.begin(); ; ++it) {
        size_t backslash_count = 0;
        while (it != arg.end() && *it == L'\\') {
            ++it;
            ++backslash_count;
        }

        if (it == arg.end()) {
            result.append(backslash_count * 2, L'\\');
            break;
        } else if (*it == L'"') {
            result.append(backslash_count * 2 + 1, L'\\');
            result.push_back(L'"');
        } else {
            result.append(backslash_count, L'\\');
            result.push_back(*it);
        }
    }
    result.push_back(L'"');
    return result;
}

ProcessResult run_process_capture_stdout(const std::string& exe_path,
                                          const std::vector<std::string>& args,
                                          int timeout_seconds) {
    ProcessResult result;

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE hRead = nullptr, hWrite = nullptr;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
        return result;
    }
    ScopedHandle read_handle(hRead);
    ScopedHandle write_handle(hWrite);

    SetHandleInformation(read_handle.handle, HANDLE_FLAG_INHERIT, 0);

    std::wstring command_line = quote_windows_argument(utf8_to_wide(exe_path));
    for (const auto& a : args) {
        command_line += L" ";
        command_line += quote_windows_argument(utf8_to_wide(a));
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags |= STARTF_USESTDHANDLES;
    si.hStdOutput = write_handle.handle;
    si.hStdError = write_handle.handle;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mutable_cmd(command_line.begin(), command_line.end());
    mutable_cmd.push_back(L'\0');

    BOOL created = CreateProcessW(
        utf8_to_wide(exe_path).c_str(),
        mutable_cmd.data(),
        nullptr, nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr, nullptr,
        &si, &pi);

    // Đóng write handle ở cha để không cản trở EOF
    write_handle = ScopedHandle(nullptr);

    if (!created) {
        return result;
    }

    ScopedHandle process_handle(pi.hProcess);
    ScopedHandle thread_handle(pi.hThread);

    result.launched = true;

    const DWORD timeout_ms = static_cast<DWORD>(timeout_seconds) * 1000;
    const auto start_time = std::chrono::steady_clock::now();

    char buffer[4096];
    DWORD bytes_read = 0;
    for (;;) {
        DWORD available = 0;
        if (PeekNamedPipe(read_handle.handle, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
            if (ReadFile(read_handle.handle, buffer, sizeof(buffer), &bytes_read, nullptr) && bytes_read > 0) {
                result.stdout_text.append(buffer, bytes_read);
            }
        }

        DWORD wait_result = WaitForSingleObject(process_handle.handle, 50);
        if (wait_result == WAIT_OBJECT_0) {
            while (PeekNamedPipe(read_handle.handle, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
                if (ReadFile(read_handle.handle, buffer, sizeof(buffer), &bytes_read, nullptr) && bytes_read > 0) {
                    result.stdout_text.append(buffer, bytes_read);
                } else {
                    break;
                }
            }
            break;
        }

        const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start_time).count();
        if (elapsed_ms >= timeout_ms) {
            TerminateProcess(process_handle.handle, 1);
            WaitForSingleObject(process_handle.handle, INFINITE);
            result.timed_out = true;
            break;
        }
    }

    DWORD exit_code = 0;
    if (!result.timed_out && GetExitCodeProcess(process_handle.handle, &exit_code)) {
        result.exit_code = static_cast<int>(exit_code);
    }

    return result;
}

#endif // _WIN32

constexpr int kExternalToolTimeoutSeconds = 30;
constexpr int kOcrPerPageTimeoutSeconds = 60;
constexpr int kMaxOcrPages = 50;

// ---------------------------------------------------------------------------
// External Extractors & OCR Fallback
// ---------------------------------------------------------------------------

std::string try_external_pdf_extractors(const fs::path& pdf_path) {
    const auto pdftotext = find_executable({"pdftotext.exe", "pdftotext"});
    if (!pdftotext.empty()) {
        ProcessResult r = run_process_capture_stdout(
            pdftotext,
            {"-layout", "-enc", "UTF-8", pdf_path.string(), "-"},
            kExternalToolTimeoutSeconds);

        if (r.launched && !r.timed_out && r.exit_code == 0 && !r.stdout_text.empty()) {
            return r.stdout_text;
        }
    }

    const auto mutool = find_executable({"mutool.exe", "mutool"});
    if (!mutool.empty()) {
        ProcessResult r = run_process_capture_stdout(
            mutool,
            {"draw", "-F", "txt", pdf_path.string()},
            kExternalToolTimeoutSeconds);

        if (r.launched && !r.timed_out && r.exit_code == 0 && !r.stdout_text.empty()) {
            return r.stdout_text;
        }
    }

    return {};
}

std::string try_ocr_fallback(const fs::path& pdf_path) {
    const auto pdftoppm = find_executable({"pdftoppm.exe", "pdftoppm"});
    const auto tesseract = find_executable({"tesseract.exe", "tesseract"});
    if (pdftoppm.empty() || tesseract.empty()) {
        return {};
    }

    std::error_code ec;
    fs::path temp_dir = fs::temp_directory_path(ec) /
        fs::path("pdfreader_ocr_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    if (ec || !fs::create_directories(temp_dir, ec)) {
        return {};
    }

    struct TempDirGuard {
        fs::path path;
        ~TempDirGuard() {
            std::error_code cleanup_ec;
            fs::remove_all(path, cleanup_ec);
        }
    } guard{temp_dir};

    const std::string image_prefix = (temp_dir / "page").string();

    ProcessResult rasterize = run_process_capture_stdout(
        pdftoppm,
        {"-png", "-r", "200", pdf_path.string(), image_prefix},
        kExternalToolTimeoutSeconds * 3);

    if (!rasterize.launched || rasterize.timed_out || rasterize.exit_code != 0) {
        std::cerr << "[PdfReader] OCR: pdftoppm rasterization failed.\n";
        return {};
    }

    std::vector<fs::path> page_images;
    for (const auto& entry : fs::directory_iterator(temp_dir, ec)) {
        if (entry.path().extension() == ".png") {
            page_images.push_back(entry.path());
        }
    }
    if (page_images.empty()) {
        return {};
    }
    std::sort(page_images.begin(), page_images.end());

    if (page_images.size() > static_cast<size_t>(kMaxOcrPages)) {
        page_images.resize(kMaxOcrPages);
    }

    std::string combined_text;
    for (const auto& image_path : page_images) {
        // Thêm tham số -l vie+eng để hỗ trợ cả tiếng Việt lẫn tiếng Anh
        ProcessResult ocr = run_process_capture_stdout(
            tesseract,
            {image_path.string(), "stdout", "-l", "vie+eng"},
            kOcrPerPageTimeoutSeconds);

        if (ocr.launched && !ocr.timed_out && ocr.exit_code == 0 && !ocr.stdout_text.empty()) {
            if (!combined_text.empty()) {
                combined_text += "\n\n";
            }
            combined_text += ocr.stdout_text;
        }
    }

    return combined_text;
}

// ---------------------------------------------------------------------------
// PoDoFo & Public API
// ---------------------------------------------------------------------------

enum class PodofoStatus {
    Success,
    Encrypted,
    NoText,
    Failed,
};

PodofoStatus extract_text_from_pdf_with_podofo(const fs::path& pdf_path, std::string& out_text) {
    try {
        PoDoFo::PdfMemDocument document;
        document.Load(pdf_path.string());

        const auto& pages = document.GetPages();
        for (unsigned page_index = 0; page_index < pages.GetCount(); ++page_index) {
            const auto& page = pages.GetPageAt(page_index);
            std::vector<PoDoFo::PdfTextEntry> entries;
            page.ExtractTextTo(entries);

            if (entries.empty()) {
                continue;
            }

            std::string page_text;
            for (const auto& entry : entries) {
                if (!entry.Text.empty()) {
                    if (!page_text.empty()) {
                        page_text += "\n";
                    }
                    page_text += entry.Text;
                }
            }

            if (!page_text.empty()) {
                if (!out_text.empty()) {
                    out_text += "\n\n";
                }
                out_text += page_text;
            }
        }

        return out_text.empty() ? PodofoStatus::NoText : PodofoStatus::Success;

    } catch (const PoDoFo::PdfError& error) {
        const auto code = error.GetError();
        const bool looks_like_password_issue =
            (code == PoDoFo::PdfErrorCode::InvalidPassword);

        if (looks_like_password_issue) {
            std::cerr << "[PdfReader] File PDF được bảo vệ bằng mật khẩu: " << error.what() << "\n";
            return PodofoStatus::Encrypted;
        }

        std::cerr << "[PdfReader] PoDoFo error: " << error.what() << "\n";
        return PodofoStatus::Failed;
    } catch (const std::exception& error) {
        std::cerr << "[PdfReader] Standard error: " << error.what() << "\n";
        return PodofoStatus::Failed;
    } catch (...) {
        std::cerr << "[PdfReader] Unknown error while reading PDF.\n";
        return PodofoStatus::Failed;
    }
}

void append_text_block(DocumentDataInput& output, const std::string& text) {
    if (text.empty()) {
        return;
    }

    InputParagraph paragraph;
    InputTextRun run;
    run.text = text;
    run.font_size = 12.0f;
    paragraph.runs.push_back(run);

    DocumentBlock block;
    block.element = paragraph;
    output.blocks.push_back(block);
}

} // namespace

DocumentDataInput parsePdfDocument(const fs::path& pdf_path) {
    DocumentDataInput output;

    std::error_code ec;
    if (!fs::exists(pdf_path, ec)) {
        std::cerr << "[PdfReader] File not found: " << pdf_path << "\n";
        return output;
    }

    // 1) PoDoFo
    std::string podofo_text;
    const PodofoStatus status = extract_text_from_pdf_with_podofo(pdf_path, podofo_text);

    if (status == PodofoStatus::Encrypted) {
        std::cerr << "[PdfReader] Không thể đọc: PDF được mã hoá / yêu cầu mật khẩu.\n";
        return output;
    }

    if (status == PodofoStatus::Success) {
        const std::string normalized = normalize_text(podofo_text, /*preserve_layout=*/false);
        if (!normalized.empty()) {
            append_text_block(output, normalized);
            return output;
        }
    }

    // 2) pdftotext / mutool
    const std::string external_text = try_external_pdf_extractors(pdf_path);
    if (!external_text.empty()) {
        const std::string normalized = normalize_text(external_text, /*preserve_layout=*/true);
        if (!normalized.empty()) {
            append_text_block(output, normalized);
            return output;
        }
    }

    // 3) OCR Fallback
    const std::string ocr_text = try_ocr_fallback(pdf_path);
    if (!ocr_text.empty()) {
        const std::string normalized = normalize_text(ocr_text, /*preserve_layout=*/true);
        if (!normalized.empty()) {
            append_text_block(output, normalized);
            return output;
        }
    }

    std::cerr << "[PdfReader] No readable text found.\n";
    return output;
}