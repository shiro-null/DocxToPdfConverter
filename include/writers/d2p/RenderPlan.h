#pragma once

#include <string>
#include <variant>
#include <vector>

namespace DocumentWriters {

struct RenderPoint {
    float x = 0.0f;
    float y = 0.0f;
};

struct RenderTextCommand {
    std::string text;
    std::string font_family;
    float font_size = 0.0f;
    bool is_bold = false;
    bool is_italic = false;
    bool is_underline = false;
    RenderPoint baseline;
    std :: string font_file_path = ""; //đường dẫn file phông chữ
};

struct RenderLineCommand {
    RenderPoint start;
    RenderPoint end;
    float thickness = 1.0f;
};

struct RenderImageCommand {
    std::string source_path;
    RenderPoint lower_left;
    float width = 0.0f;
    float height = 0.0f;
};

struct RenderRectangleCommand {
    RenderPoint lower_left;
    float width = 0.0f;
    float height = 0.0f;
    std::string fill_color;
};

using RenderCommand = std::variant<RenderLineCommand, RenderImageCommand, RenderRectangleCommand, RenderTextCommand>;

struct PageRenderPlan {
    float width = 0.0f;
    float height = 0.0f;
    std::vector<RenderCommand> commands;
};

} // namespace DocumentWriters
