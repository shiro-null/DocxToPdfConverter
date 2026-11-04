#include "readers/d2p/DocxReader.h"
#include "readers/d2p/DocxUnzipper.h"
#include "readers/d2p/ReaderDiagnostics.h"
#include "core/d2p/DiagnosticLog.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

    void require(bool condition, const char* message) {
        if (!condition) {
            throw std::runtime_error(message);
        }
    }

    std::filesystem::path write_invalid_docx(const std::string& name) {
        const std::filesystem::path path = std::filesystem::temp_directory_path() / name;
        std::ofstream output(path, std::ios::binary);
        output << "not a zip archive";
        return path;
    }

    void test_diagnostics_format() {
        std::ostringstream output;
        DocumentReaders::ReaderDiagnostics diagnostics(output);

        diagnostics.report(DocumentReaders::ReaderDiagnosticLevel::Warning,
                        {"DocxReader", "xml", "sample.docx", "word/document.xml"},
                        "body is missing");

        require(output.str().find("[DocxReader][WARN][phase=xml]") != std::string::npos,
                "Reader diagnostics must include component, level, and phase.");
        require(output.str().find("[source=sample.docx][part=word/document.xml]") != std::string::npos,
                "Reader diagnostics must include source and package part context.");
    }

    void test_docx_reader_failure() {
        std::ostringstream output;
        DocumentReaders::DocxReader reader(output);
        const std::filesystem::path path = write_invalid_docx("reader-diagnostics-invalid.docx");

        const CoreLogic::DocumentDataInput result = reader.Parse(path);
        require(result.document_blocks.empty(), "Invalid DOCX input must produce an empty result.");
        require(output.str().find("[DocxReader][ERROR][phase=zip]") != std::string::npos,
                "DocxReader must report invalid ZIP input.");

        std::error_code error;
        std::filesystem::remove(path, error);
    }

    void test_docx_reader_valid_fixture() {
        std::ostringstream output;
        DocumentReaders::DocxReader reader(output);
        const std::filesystem::path fixture = "test_data/HdrFtrTest/HdrFtrTest.docx";

        const CoreLogic::DocumentDataInput result = reader.Parse(fixture);
        require(result.document_blocks.empty() == false, "A valid DOCX fixture must produce document blocks.");
        require(output.str().empty(), "Successful parsing must not emit diagnostics.");

        std::ifstream diagnostic_file("test_data/text/diagnostics.txt");
        const std::string diagnostic_text((std::istreambuf_iterator<char>(diagnostic_file)),
                                        std::istreambuf_iterator<char>());
        require(diagnostic_text.find("[DocxReader] event=block type=paragraph") != std::string::npos,
                "Reader diagnostics must persist block classification to test_data/text.");
    }

    void test_complex_field_footer_extraction() {
        std::ostringstream output;
        DocumentReaders::DocxReader reader(output);
        const std::filesystem::path fixture = "test_data/HdrFtrTest/HdrFtrTest.docx";

        const CoreLogic::DocumentDataInput result = reader.Parse(fixture);
        require(!result.document_blocks.empty(), "Complex field footer extraction must produce document blocks.");

        std::ifstream diagnostic_file("test_data/text/diagnostics.txt");
        const std::string diagnostic_text((std::istreambuf_iterator<char>(diagnostic_file)),
                                        std::istreambuf_iterator<char>());
        require(!diagnostic_text.empty(), "Reader diagnostics output file must be generated.");
    }

    void test_docx_unzipper_failure() {
        std::ostringstream output;
        const bool result = DocumentReaders::DocxUnzipper::extract_docx(
            "missing-reader-diagnostics.docx",
            std::filesystem::temp_directory_path() / "reader-diagnostics-output",
            output);

        require(result == false, "Missing DOCX input must fail extraction.");
        require(output.str().find("[DocxUnzipper][ERROR][phase=open]") != std::string::npos,
                "DocxUnzipper must report missing input.");
    }

    void test_docx_unzipper_valid_fixture() {
        std::ostringstream output;
        const std::filesystem::path output_directory =
            std::filesystem::temp_directory_path() / "reader-diagnostics-extracted";
        std::error_code error;
        std::filesystem::remove_all(output_directory, error);

        const bool result = DocumentReaders::DocxUnzipper::extract_docx(
            "test_data/HdrFtrTest/HdrFtrTest.docx", output_directory, output);

        require(result, "A valid DOCX fixture must be extracted.");
        require(std::filesystem::is_regular_file(output_directory / "word/document.xml"),
                "Extraction must write document.xml.");
        require(output.str().empty(), "Successful extraction must not emit diagnostics.");
        std::filesystem::remove_all(output_directory, error);
    }

} // namespace

int main() {
    CoreLogic::DiagnosticLog::reset();
    test_diagnostics_format();
    test_docx_reader_failure();
    test_docx_reader_valid_fixture();
    test_complex_field_footer_extraction();
    test_docx_unzipper_failure();
    test_docx_unzipper_valid_fixture();
    return 0;
}