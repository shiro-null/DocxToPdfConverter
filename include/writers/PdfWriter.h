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
    bool isValidCoordinate(float value) const;
    float normalizedFontSize(float value) const;
    float normalizedThickness(float value) const;

public:
    PdfWriter() = default;
    ~PdfWriter() override = default;

    bool write(const DocumentDataOutput& data, const std::string& output_path) override;
};