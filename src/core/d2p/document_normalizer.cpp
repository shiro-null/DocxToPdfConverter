#include "core/d2p/DocumentNormalizer.h"

namespace CoreLogic {

    DocumentNormalizer::DocumentNormalizer() {
        register_standard_normalization_passes(registered_passes);
    }

    void DocumentNormalizer::register_custom_pass(std::unique_ptr<INormalizationPass> custom_pass) {
        if (custom_pass != nullptr) {
            registered_passes.push_back(std::move(custom_pass));
        }
    }

    NormalizedDocument DocumentNormalizer::normalize_document(const DocumentDataInput& raw_input_document) const {
        NormalizedDocument normalized_document;
        NormalizationContext normalization_context(normalized_document);

        for (const std::unique_ptr<INormalizationPass>& normalization_pass : registered_passes) {
            if (normalization_pass != nullptr) {
                normalization_pass->execute_pass(raw_input_document, normalized_document, normalization_context);
            }
        }

        return normalized_document;
    }

} // namespace CoreLogic
