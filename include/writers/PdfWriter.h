#pragma once
#include "IDocumentWriter.h"
#include <podofo/podofo.h>
#include <podofo/main/PdfMemDocument.h>

class PdfWriter : public IDocumentWriter {
private:
    PoDoFo::PdfFont* getOrCreateFont(PoDoFo::PdfMemDocument& document, 
                                     const std::string& fontFamily, 
                                     bool isBold, 
                                     bool isItalic);

public:
    PdfWriter() = default;
    ~PdfWriter() override = default;

    bool write(const DocumentDataOutput& data, const std::string& output_path) override;
};