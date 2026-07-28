#pragma once
#include "IDocumentReader.h"
#include <string>

namespace DocumentReaders {
    // Class chuyên trị móc ruột file Word XML
    class DocxReader : public IDocumentReader {
    public:
        DocxReader() = default;
        ~DocxReader() override = default;

        // Bắt buộc triển khai hàm Parse của sếp IDocumentReader giao phó
        DocumentDataInput Parse(const std::string& documentContent) override;
    };
}