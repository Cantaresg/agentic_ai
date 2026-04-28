#pragma once

#include <optional>
#include <string>

struct PromptParams {
    std::string mode = "t2i";
    std::string prompt;
    std::string negative_prompt;
    std::string image_path;
    std::optional<int> seed;
    std::optional<int> steps;
    std::optional<double> cfg;
    std::optional<int> width;
    std::optional<int> height;
    std::optional<int> frames;
    std::optional<double> denoise;
    std::optional<double> fps;
    /// For mode == "ti2v" only: run multiple back-to-back generations (shorter runs reduce drift per clip).
    int ti2v_segment_count = 1;
    /// Frames overlapped when stitching segment outputs in post (0 = abutted clips). Not applied automatically.
    int ti2v_overlap_frames = 0;
};