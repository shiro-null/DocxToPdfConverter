#pragma once

#include "core/d2p/DocumentData.h"
#include "core/d2p/LayoutMeasurer.h"
#include "core/d2p/PaginatedDocument.h"

namespace CoreLogic {

    class LayoutEmitter {
    private:
        const LayoutMeasurer& layout_measurer_reference;

    public:
        explicit LayoutEmitter(const LayoutMeasurer& layout_measurer);
        ~LayoutEmitter() = default;

        DocumentDataOutput emit_paginated_document(
            const PaginatedDocument& paginated_document
        ) const;
    };

} // namespace CoreLogic