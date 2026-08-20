#pragma once

#include <filesystem>

namespace PoDoFo { class PdfMemDocument; }

namespace DocumentWriters {

class PdfSerializer {
public:
    void serialize(PoDoFo::PdfMemDocument& document, const std::filesystem::path& temporary_path) const;
};

} // namespace DocumentWriters
