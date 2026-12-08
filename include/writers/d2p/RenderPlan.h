#pragma once

#include <string>
#include <variant>
#include <vector>

namespace DocumentWriters {

struct RenderPoint {
    float x = 0.0f;
    float y = 0.0f;
};

struct RenderRectangleCommand {
    RenderPoint lower_left;
    float width = 0.0f;
    float height = 0.0f;
    std::string fill_color;
};

struct RenderTextCommand {
    std::string text;
    std::string font_family;
    std::string font_file_path;
    float font_size = 0.0f;
    bool is_bold = false;
    bool is_italic = false;
    bool is_underline = false;
    bool is_strikethrough = false;
    std::string text_color;
    float character_spacing_in_points = 0.0f;
    float layout_width_in_points = 0.0f;
    RenderPoint baseline;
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
    float rotation_degrees = 0.0f;
};

using RenderCommand = std::variant<
    RenderRectangleCommand,
    RenderImageCommand,
    RenderLineCommand,
    RenderTextCommand
>;

struct PageRenderPlan {
    float width = 0.0f;
    float height = 0.0f;
    std::vector<RenderCommand> commands;
};

} // namespace DocumentWriters