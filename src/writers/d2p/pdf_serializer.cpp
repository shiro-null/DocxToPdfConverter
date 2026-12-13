#include "writers/d2p/PdfSerializer.h"

#include <podofo/podofo.h>

namespace DocumentWriters {

void PdfSerializer::serialize(PoDoFo::PdfMemDocument& document,
                              const std::filesystem::path& temporary_path) const {
    document.Save(temporary_path.u8string());
}

} // namespace DocumentWriters
