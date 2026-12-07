#pragma once

#include "core/d2p/MeasuredDocument.h"
#include "core/d2p/PaginatedDocument.h"

namespace CoreLogic {

    class LayoutPaginator {
    public:
        PaginatedDocument paginate_measured_document(
            const MeasuredDocument& measured_document
        ) const;
    };

} // namespace CoreLogic