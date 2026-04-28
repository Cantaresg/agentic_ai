#include "app_config.h"
#include "comfy_client.h"
#include "job_queue.h"
#include "prompt_manager.h"
#include "prompt_params.h"
#include "workflow_repository.h"
#include "workflow_submit_normalizer.h"

#include <filesystem>
#include <fstream>
#include <chrono>
#include <thread>
#include <iostream>
#include <stdexcept>
#include <string>
#include <cstdio>
#include <ctime>
#include <algorithm>

namespace {
void PrintUsage() {
    std::cout << "Usage:\n"
              << "  agentic_ai --ping [--config <path>]\n"
              << "  agentic_ai --enhance <prompt> [--mode <t2i|i2i|ti2v>] [--config <path>]\n"
              << "  agentic_ai --prepare --mode <t2i|i2i|ti2v> --prompt <text> [options]\n"
              << "             options: [--negative <text>] [--seed <int>] [--steps <int>] [--cfg <float>]\n"
              << "                      [--width <int>] [--height <int>] [--frames <int>]\n"
              << "                      [--out <path>] [--config <path>]\n"
              << "  agentic_ai --submit --payload <path> [--config <path>]\n"
              << "  agentic_ai --wait --prompt-id <id> [--timeout-seconds <int>] [--poll-seconds <int>] [--config <path>]\n"
              << "  agentic_ai --download --prompt-id <id> [--output-dir <path>] [--config <path>]\n"
              << "  agentic_ai --run --mode <t2i|i2i|ti2v> --prompt <text> [options]\n"
              << "             options: [--negative <text>] [--seed <int>] [--steps <int>] [--cfg <float>]\n"
              << "                      [--width <int>] [--height <int>] [--frames <int>] [--fps <float>] [--denoise <float>]\n"
              << "                      [--ti2v-segments <int>] [--ti2v-overlap-frames <int>]\n"
              << "                      [--timeout-seconds <int>] [--poll-seconds <int>] [--output-dir <path>] [--config <path>]\n"
              << "Note: --timeout-seconds 0 means wait indefinitely for ComfyUI to finish.\n";
}

std::string FormatTimestampForPrefix() {
    const std::time_t tt = std::time(nullptr);
    std::tm local_tm {};
#if defined(_WIN32)
    localtime_s(&local_tm, &tt);
#else
    localtime_r(&tt, &local_tm);
#endif
    char buf[32];
    if (std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &local_tm) <= 0) {
        return "run";
    }
    return std::string(buf);
}

std::string ReadTextFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("Unable to open file: " + path);
    }

    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return content;
}

void WriteTextFile(const std::string& path, const std::string& content) {
    std::filesystem::path fs_path(path);
    if (fs_path.has_parent_path()) {
        std::filesystem::create_directories(fs_path.parent_path());
    }

    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        throw std::runtime_error("Unable to write output file: " + path);
    }

    out << content;
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc < 2) {
            PrintUsage();
            return 1;
        }

        std::string config_path = "config/app_config.example.json";
        std::string mode = "t2i";
        std::string prompt_to_enhance;
        std::string output_path;
        std::string payload_path;
        std::string prompt_id;
        std::string output_dir_override;

        bool ping_mode = false;
        bool enhance_mode = false;
        bool prepare_mode = false;
        bool submit_mode = false;
        bool wait_mode = false;
        bool download_mode = false;
        bool run_mode = false;
        int timeout_seconds = 0;
        int poll_seconds = 2;
        PromptParams prompt_params;

        WorkflowPatchOptions patch_options;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--ping") {
                ping_mode = true;
            } else if (arg == "--enhance" && i + 1 < argc) {
                enhance_mode = true;
                prompt_to_enhance = argv[++i];
            } else if (arg == "--prepare") {
                prepare_mode = true;
            } else if (arg == "--submit") {
                submit_mode = true;
            } else if (arg == "--wait") {
                wait_mode = true;
            } else if (arg == "--download") {
                download_mode = true;
            } else if (arg == "--run") {
                run_mode = true;
            } else if (arg == "--payload" && i + 1 < argc) {
                payload_path = argv[++i];
            } else if (arg == "--prompt-id" && i + 1 < argc) {
                prompt_id = argv[++i];
            } else if (arg == "--timeout-seconds" && i + 1 < argc) {
                timeout_seconds = std::stoi(argv[++i]);
            } else if (arg == "--poll-seconds" && i + 1 < argc) {
                poll_seconds = std::stoi(argv[++i]);
            } else if (arg == "--output-dir" && i + 1 < argc) {
                output_dir_override = argv[++i];
            } else if (arg == "--mode" && i + 1 < argc) {
                mode = argv[++i];
                prompt_params.mode = mode;
            } else if (arg == "--prompt" && i + 1 < argc) {
                patch_options.positive_prompt = argv[++i];
                prompt_params.prompt = patch_options.positive_prompt;
            } else if (arg == "--negative" && i + 1 < argc) {
                patch_options.negative_prompt = argv[++i];
                prompt_params.negative_prompt = patch_options.negative_prompt;
            } else if (arg == "--seed" && i + 1 < argc) {
                patch_options.seed = std::stoi(argv[++i]);
                prompt_params.seed = patch_options.seed;
            } else if (arg == "--steps" && i + 1 < argc) {
                patch_options.steps = std::stoi(argv[++i]);
                prompt_params.steps = patch_options.steps;
            } else if (arg == "--cfg" && i + 1 < argc) {
                patch_options.cfg = std::stod(argv[++i]);
                prompt_params.cfg = patch_options.cfg;
            } else if (arg == "--width" && i + 1 < argc) {
                patch_options.width = std::stoi(argv[++i]);
                prompt_params.width = patch_options.width;
            } else if (arg == "--height" && i + 1 < argc) {
                patch_options.height = std::stoi(argv[++i]);
                prompt_params.height = patch_options.height;
            } else if (arg == "--frames" && i + 1 < argc) {
                patch_options.frames = std::stoi(argv[++i]);
                prompt_params.frames = patch_options.frames;
            } else if (arg == "--fps" && i + 1 < argc) {
                prompt_params.fps = std::stod(argv[++i]);
            } else if (arg == "--denoise" && i + 1 < argc) {
                prompt_params.denoise = std::stod(argv[++i]);
            } else if (arg == "--ti2v-segments" && i + 1 < argc) {
                prompt_params.ti2v_segment_count = std::stoi(argv[++i]);
            } else if (arg == "--ti2v-overlap-frames" && i + 1 < argc) {
                prompt_params.ti2v_overlap_frames = std::stoi(argv[++i]);
            } else if (arg == "--out" && i + 1 < argc) {
                output_path = argv[++i];
            } else if (arg == "--config" && i + 1 < argc) {
                config_path = argv[++i];
            } else {
                std::cerr << "Unknown argument: " << arg << "\n";
                PrintUsage();
                return 1;
            }
        }

        int selected_modes = 0;
        selected_modes += ping_mode ? 1 : 0;
        selected_modes += enhance_mode ? 1 : 0;
        selected_modes += prepare_mode ? 1 : 0;
        selected_modes += submit_mode ? 1 : 0;
        selected_modes += wait_mode ? 1 : 0;
        selected_modes += download_mode ? 1 : 0;
        selected_modes += run_mode ? 1 : 0;
        if (selected_modes != 1) {
            std::cerr << "Choose exactly one mode: --ping, --enhance, --prepare, --submit, --wait, --download, or --run." << std::endl;
            PrintUsage();
            return 1;
        }

        const AppConfig config = ConfigService::LoadFromJsonFile(config_path);
        ComfyClient comfy_client(config);

        if (enhance_mode) {
            const std::string enhanced = PromptManager::EnhanceWithFallback(config, prompt_to_enhance, mode);
            if (enhanced == prompt_to_enhance) {
                std::cout << "Prompt unchanged (manager disabled or fallback triggered).\n";
            } else {
                std::cout << "Prompt enhanced successfully.\n";
            }
            std::cout << enhanced << "\n";
            return 0;
        }

        if (prepare_mode) {
            if (patch_options.positive_prompt.empty()) {
                throw std::runtime_error("--prepare requires --prompt.");
            }

            const std::string workflow = WorkflowRepository::LoadTemplate(config, mode);
            const std::string patched = WorkflowPatcher::Apply(workflow, patch_options);

            if (output_path.empty()) {
                output_path = config.output_dir + "/prepared_" + mode + ".json";
            }

            WriteTextFile(output_path, patched);
            std::cout << "Prepared workflow saved: " << output_path << "\n";
            std::cout << "Template source: " << WorkflowRepository::ResolveTemplatePath(config, mode) << "\n";
            return 0;
        }

        if (submit_mode) {
            if (payload_path.empty()) {
                throw std::runtime_error("--submit requires --payload <path>.");
            }

            const std::string payload = ReadTextFile(payload_path);
            const std::string prompt_json = WorkflowSubmitNormalizer::ToPromptJson(payload);
            const std::string prompt_id = comfy_client.SubmitPrompt(prompt_json);
            std::cout << "ComfyUI prompt submitted successfully.\n";
            std::cout << "prompt_id: " << prompt_id << "\n";
            return 0;
        }

        if (wait_mode) {
            if (prompt_id.empty()) {
                throw std::runtime_error("--wait requires --prompt-id <id>.");
            }
            const auto started = std::chrono::steady_clock::now();
            while (true) {
                if (comfy_client.IsPromptFinished(prompt_id)) {
                    std::cout << "Prompt finished: " << prompt_id << "\n";
                    return 0;
                }
                if (timeout_seconds > 0) {
                    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                        std::chrono::steady_clock::now() - started).count();
                    if (elapsed >= timeout_seconds) {
                        throw std::runtime_error("Timed out waiting for prompt completion: " + prompt_id);
                    }
                }
                std::this_thread::sleep_for(std::chrono::seconds(poll_seconds));
            }
        }

        if (download_mode) {
            if (prompt_id.empty()) {
                throw std::runtime_error("--download requires --prompt-id <id>.");
            }

            std::string empty_hint;
            const std::vector<ComfyOutputFile> files = comfy_client.GetPromptOutputFiles(prompt_id, &empty_hint);
            if (files.empty()) {
                throw std::runtime_error("No downloadable outputs found for prompt_id: " + prompt_id + " " + empty_hint);
            }

            const std::string output_dir = output_dir_override.empty() ? config.output_dir : output_dir_override;
            std::filesystem::create_directories(output_dir);

            for (const auto& file : files) {
                const std::filesystem::path out_path = std::filesystem::path(output_dir) / file.filename;
                comfy_client.DownloadOutputFile(file, out_path.string());
                std::cout << "Downloaded: " << out_path.string() << "\n";
            }
            return 0;
        }

        if (run_mode) {
            if (prompt_params.prompt.empty()) {
                throw std::runtime_error("--run requires --prompt.");
            }
            if (prompt_params.mode == "ti2v") {
                if (prompt_params.ti2v_segment_count < 1) {
                    throw std::runtime_error("--ti2v-segments must be >= 1.");
                }
                if (prompt_params.ti2v_overlap_frames < 0) {
                    throw std::runtime_error("--ti2v-overlap-frames must be >= 0.");
                }
                if (prompt_params.frames.has_value() && *prompt_params.frames > 0 &&
                    prompt_params.ti2v_overlap_frames >= *prompt_params.frames) {
                    throw std::runtime_error("TI2V overlap must be less than --frames (when frames > 0).");
                }
            } else {
                prompt_params.ti2v_segment_count = 1;
                prompt_params.ti2v_overlap_frames = 0;
            }

            JobQueue::ExecuteSingle([&]() {
                const std::string enhanced_prompt = PromptManager::EnhanceWithFallback(config, prompt_params.prompt, prompt_params.mode);
                prompt_params.prompt = enhanced_prompt;
                if (prompt_params.mode == "ti2v" && prompt_params.ti2v_overlap_frames > 0) {
                    std::cout << "TI2V overlap: " << prompt_params.ti2v_overlap_frames
                              << " frames (post-process stitch; not applied automatically by this tool).\n";
                }
                const int segments =
                    (prompt_params.mode == "ti2v") ? std::max(1, prompt_params.ti2v_segment_count) : 1;
                for (int seg = 0; seg < segments; ++seg) {
                    if (segments > 1) {
                        std::cout << "--- TI2V segment " << (seg + 1) << " / " << segments << " ---\n";
                    }
                    WorkflowPatchOptions run_patch = WorkflowPatcher::FromPromptParams(prompt_params);
                    if (segments > 1) {
                        char segbuf[8];
                        std::snprintf(segbuf, sizeof(segbuf), "%02d", seg + 1);
                        run_patch.output_filename_prefix = std::string("run_") + FormatTimestampForPrefix() +
                            "_seg" + segbuf;
                        std::cout << "VHS filename_prefix: " << run_patch.output_filename_prefix << "\n";
                    }

                    const std::string workflow = WorkflowRepository::LoadTemplate(config, prompt_params.mode);
                    const std::string patched_workflow = WorkflowPatcher::Apply(workflow, run_patch);
                    const std::string prompt_json = WorkflowSubmitNormalizer::ToPromptJson(patched_workflow);
                    const std::string run_prompt_id = comfy_client.SubmitPrompt(prompt_json);
                    std::cout << "Submitted prompt_id: " << run_prompt_id << "\n";

                    const auto started = std::chrono::steady_clock::now();
                    while (true) {
                        if (comfy_client.IsPromptFinished(run_prompt_id)) {
                            break;
                        }
                        if (timeout_seconds > 0) {
                            const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                                std::chrono::steady_clock::now() - started).count();
                            if (elapsed >= timeout_seconds) {
                                throw std::runtime_error("Timed out waiting for prompt completion: " + run_prompt_id);
                            }
                        }
                        std::this_thread::sleep_for(std::chrono::seconds(poll_seconds));
                    }
                    std::cout << "Prompt finished: " << run_prompt_id << "\n";

                    std::string empty_hint;
                    const std::vector<ComfyOutputFile> files =
                        comfy_client.GetPromptOutputFiles(run_prompt_id, &empty_hint);
                    if (files.empty()) {
                        throw std::runtime_error("No downloadable outputs found for prompt_id: " + run_prompt_id + " " +
                                                 empty_hint);
                    }
                    const std::string output_dir = output_dir_override.empty() ? config.output_dir : output_dir_override;
                    std::filesystem::create_directories(output_dir);
                    for (const auto& file : files) {
                        const std::filesystem::path out_path = std::filesystem::path(output_dir) / file.filename;
                        comfy_client.DownloadOutputFile(file, out_path.string());
                        std::cout << "Downloaded: " << out_path.string() << "\n";
                    }
                }
            });
            return 0;
        }

        const bool healthy = comfy_client.PingSystemStats();
        if (healthy) {
            std::cout << "ComfyUI ping successful at " << config.comfy_base_url << "\n";
            return 0;
        }

        std::cerr << "ComfyUI ping failed at " << config.comfy_base_url << "\n";
        return 2;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }
}