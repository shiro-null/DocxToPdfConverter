#pragma once

#include "RenderPlan.h"

namespace DocumentWriters {

class CoreCoordinateAdapter {
public:
    RenderPoint to_pdf_point(float core_x, float core_y) const;
};

} // namespace DocumentWriters
