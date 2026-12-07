#pragma once

#include "core/d2p/DocumentData.h"
#include "core/d2p/DocumentNormalizer.h"
#include "core/d2p/FreeTypeHarfBuzzMetricsProvider.h"
#include "core/d2p/LayoutEmitter.h"
#include "core/d2p/LayoutPaginator.h"
#include "core/d2p/MeasuredDocument.h"
#include "core/d2p/NormalizedDocument.h"
#include "core/d2p/PaginatedDocument.h"

namespace CoreLogic {

    class LayoutEngine {
    private:
        DocumentNormalizer document_normalizer;
        mutable FreeTypeHarfBuzzMetricsProvider font_metrics_provider;
        LayoutPaginator document_layout_paginator;

    public:
        LayoutEngine() = default;
        ~LayoutEngine() = default;

        NormalizedDocument normalize_document_input(
            const DocumentDataInput& input_document_data
        ) const;

        MeasuredDocument measure_normalized_document(
            const NormalizedDocument& normalized_document,
            MissingFontPolicy missing_font_policy = MissingFontPolicy::SubstituteWithWarning
        ) const;

        PaginatedDocument paginate_measured_document(
            const MeasuredDocument& measured_document
        ) const;

        DocumentDataOutput emit_paginated_document(
            const PaginatedDocument& paginated_document,
            MissingFontPolicy missing_font_policy = MissingFontPolicy::SubstituteWithWarning
        ) const;

        DocumentDataOutput calculate_document_layout(
            const DocumentDataInput& input_document_data,
            MissingFontPolicy missing_font_policy = MissingFontPolicy::SubstituteWithWarning
        );
    };

} // namespace CoreLogic