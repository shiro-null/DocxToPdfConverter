#pragma once

#include "CoreCoordinateAdapter.h"
#include "RenderPlan.h"
#include "core/d2p/DocumentData.h"

namespace DocumentWriters {

class PageRenderPlanner {
public:
    explicit PageRenderPlanner(const CoreCoordinateAdapter& coordinate_adapter);

    PageRenderPlan create_plan(const CoreLogic::OutputPage& page) const;

private:
    const CoreCoordinateAdapter& coordinate_adapter;
};

} // namespace DocumentWriters
