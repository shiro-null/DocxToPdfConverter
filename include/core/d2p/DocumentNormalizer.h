#pragma once

#include "core/d2p/DocumentData.h"
#include "core/d2p/INormalizationPass.h"
#include "core/d2p/NormalizedDocument.h"
#include <memory>
#include <vector>

namespace CoreLogic {

    class DocumentNormalizer {
    private:
        std::vector<std::unique_ptr<INormalizationPass>> registered_passes;

    public:
        DocumentNormalizer();
        ~DocumentNormalizer() = default;

        DocumentNormalizer(const DocumentNormalizer&) = delete;
        DocumentNormalizer& operator=(const DocumentNormalizer&) = delete;
        DocumentNormalizer(DocumentNormalizer&&) noexcept = default;
        DocumentNormalizer& operator=(DocumentNormalizer&&) noexcept = default;

        void register_custom_pass(std::unique_ptr<INormalizationPass> custom_pass);

        NormalizedDocument normalize_document(const DocumentDataInput& raw_input_document) const;
    };

} // namespace CoreLogic
