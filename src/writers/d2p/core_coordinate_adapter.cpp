#include "writers/d2p/CoreCoordinateAdapter.h"

namespace DocumentWriters {

RenderPoint CoreCoordinateAdapter::to_pdf_point(float core_x, float core_y) const {
    // Core output already uses the PDF Cartesian coordinate system.
    return { core_x, core_y };
}

} // namespace DocumentWriters
