#include "gui_main_window.h"
#include "app_config.h"
#include "comfy_client.h"
#include "job_queue.h"
#include "prompt_manager.h"
#include "prompt_params.h"
#include "workflow_repository.h"
#include "workflow_submit_normalizer.h"

#include <nlohmann/json.hpp>

#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QFileInfo>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <thread>

namespace {
using json = nlohmann::json;
}

GuiMainWindow::GuiMainWindow(QWidget* parent) : QMainWindow(parent) {
    BuildUi();
    ApplyModernTheme();
}

void GuiMainWindow::BuildUi() {
    setWindowTitle("Agentic AI Studio");
    resize(1060, 760);

    auto* root = new QWidget(this);
    auto* main_layout = new QVBoxLayout(root);
    main_layout->setContentsMargins(20, 20, 20, 20);
    main_layout->setSpacing(14);

    auto* header = new QFrame(root);
    header->setObjectName("HeaderCard");
    auto* header_layout = new QVBoxLayout(header);
    auto* title = new QLabel("Agentic AI Studio", header);
    title->setObjectName("AppTitle");
    auto* subtitle = new QLabel("Modern desktop runner for T2I, I2I, and TI2V workflows", header);
    subtitle->setObjectName("AppSubtitle");
    header_layout->addWidget(title);
    header_layout->addWidget(subtitle);
    main_layout->addWidget(header);

    auto* settings_group = new QGroupBox("Generation Settings", root);
    auto* grid = new QGridLayout(settings_group);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);

    mode_combo_ = new QComboBox(settings_group);
    mode_combo_->addItems({"t2i", "i2i", "ti2v"});

    prompt_edit_ = new QTextEdit(settings_group);
    prompt_edit_->setPlaceholderText("Describe what you want to generate...");
    prompt_edit_->setFixedHeight(80);

    negative_edit_ = new QTextEdit(settings_group);
    negative_edit_->setPlaceholderText("Optional negatives (e.g. blurry, low quality)...");
    negative_edit_->setFixedHeight(64);

    seed_spin_ = new QSpinBox(settings_group);
    seed_spin_->setRange(0, 999999999);
    // 0 means "randomize each run" to avoid Comfy full-cache runs that may report empty outputs.
    seed_spin_->setValue(0);

    steps_spin_ = new QSpinBox(settings_group);
    steps_spin_->setRange(1, 200);
    steps_spin_->setValue(28);

    cfg_spin_ = new QDoubleSpinBox(settings_group);
    cfg_spin_->setRange(1.0, 20.0);
    cfg_spin_->setSingleStep(0.5);
    cfg_spin_->setValue(6.0);

    width_spin_ = new QSpinBox(settings_group);
    width_spin_->setRange(128, 2048);
    width_spin_->setSingleStep(64);
    width_spin_->setValue(640);

    height_spin_ = new QSpinBox(settings_group);
    height_spin_->setRange(128, 2048);
    height_spin_->setSingleStep(64);
    height_spin_->setValue(480);

    frames_spin_ = new QSpinBox(settings_group);
    frames_spin_->setRange(1, 240);
    frames_spin_->setValue(16);

    fps_spin_ = new QDoubleSpinBox(settings_group);
    fps_spin_->setRange(1.0, 60.0);
    fps_spin_->setSingleStep(1.0);
    fps_spin_->setValue(16.0);

    denoise_spin_ = new QDoubleSpinBox(settings_group);
    denoise_spin_->setRange(0.0, 1.0);
    denoise_spin_->setSingleStep(0.05);
    denoise_spin_->setValue(1.0);

    ti2v_segment_spin_ = new QSpinBox(settings_group);
    ti2v_segment_spin_->setRange(1, 64);
    ti2v_segment_spin_->setValue(1);

    ti2v_overlap_spin_ = new QSpinBox(settings_group);
    ti2v_overlap_spin_->setRange(0, 240);
    ti2v_overlap_spin_->setValue(0);

    timeout_spin_ = new QSpinBox(settings_group);
    timeout_spin_->setRange(0, 86400);
    timeout_spin_->setValue(0);
    timeout_spin_->setToolTip("0 = wait until ComfyUI finishes (no client-side timeout).");

    poll_spin_ = new QSpinBox(settings_group);
    poll_spin_->setRange(1, 30);
    poll_spin_->setValue(2);

    config_path_edit_ = new QLineEdit(ResolveDefaultConfigPath(), settings_group);
    output_dir_edit_ = new QLineEdit(ResolveDefaultOutputDir(), settings_group);
    image_path_edit_ = new QLineEdit(settings_group);
    image_path_edit_->setPlaceholderText("Path to source image (required for i2i)");
    browse_image_button_ = new QPushButton("Browse...", settings_group);

    int r = 0;
    grid->addWidget(new QLabel("Mode"), r, 0);            grid->addWidget(mode_combo_, r, 1);
    grid->addWidget(new QLabel("Seed"), r, 2);            grid->addWidget(seed_spin_, r, 3);
    grid->addWidget(new QLabel("Steps"), r, 4);           grid->addWidget(steps_spin_, r, 5);
    ++r;
    grid->addWidget(new QLabel("CFG"), r, 0);             grid->addWidget(cfg_spin_, r, 1);
    grid->addWidget(new QLabel("Width"), r, 2);           grid->addWidget(width_spin_, r, 3);
    grid->addWidget(new QLabel("Height"), r, 4);          grid->addWidget(height_spin_, r, 5);
    ++r;
    grid->addWidget(new QLabel("Frames"), r, 0);          grid->addWidget(frames_spin_, r, 1);
    grid->addWidget(new QLabel("FPS"), r, 2);             grid->addWidget(fps_spin_, r, 3);
    grid->addWidget(new QLabel("Denoise"), r, 4);         grid->addWidget(denoise_spin_, r, 5);
    ++r;
    grid->addWidget(new QLabel("TI2V segments"), r, 0);
    grid->addWidget(ti2v_segment_spin_, r, 1);
    grid->addWidget(new QLabel("Overlap (frames)"), r, 2);
    grid->addWidget(ti2v_overlap_spin_, r, 3);
    auto* ti2v_hint =
        new QLabel("ti2v: run multiple shorter jobs; overlap is for manual stitching / future automation", settings_group);
    ti2v_hint->setWordWrap(true);
    ti2v_hint->setStyleSheet("color:#8b98ac;font-size:11px;");
    grid->addWidget(ti2v_hint, r, 4, 1, 2);
    ++r;
    grid->addWidget(new QLabel("Timeout (s)"), r, 0);     grid->addWidget(timeout_spin_, r, 1);
    grid->addWidget(new QLabel("Poll (s)"), r, 2);        grid->addWidget(poll_spin_, r, 3);
    ++r;
    grid->addWidget(new QLabel("Config Path"), r, 0);     grid->addWidget(config_path_edit_, r, 1, 1, 5);
    ++r;
    grid->addWidget(new QLabel("Output Dir"), r, 0);      grid->addWidget(output_dir_edit_, r, 1, 1, 5);
    ++r;
    grid->addWidget(new QLabel("Input Image"), r, 0);     grid->addWidget(image_path_edit_, r, 1, 1, 4); grid->addWidget(browse_image_button_, r, 5);
    ++r;
    grid->addWidget(new QLabel("Prompt"), r, 0);          grid->addWidget(prompt_edit_, r, 1, 1, 5);
    ++r;
    grid->addWidget(new QLabel("Negative"), r, 0);        grid->addWidget(negative_edit_, r, 1, 1, 5);

    main_layout->addWidget(settings_group);

    auto* action_row = new QHBoxLayout();
    run_button_ = new QPushButton("Run Generation", root);
    run_button_->setObjectName("PrimaryButton");
    resume_button_ = new QPushButton("Resume Last Run", root);
    resume_button_->setObjectName("SecondaryButton");
    stitch_button_ = new QPushButton("Stitch Segments", root);
    stitch_button_->setObjectName("SecondaryButton");
    open_output_button_ = new QPushButton("Open Output Folder", root);
    open_output_button_->setObjectName("SecondaryButton");
    action_row->addWidget(run_button_);
    action_row->addWidget(resume_button_);
    action_row->addWidget(stitch_button_);
    action_row->addWidget(open_output_button_);
    action_row->addStretch();
    main_layout->addLayout(action_row);

    auto* log_group = new QGroupBox("Execution Log", root);
    auto* log_layout = new QVBoxLayout(log_group);
    log_output_ = new QPlainTextEdit(log_group);
    log_output_->setReadOnly(true);
    log_output_->setMinimumHeight(220);
    log_layout->addWidget(log_output_);
    main_layout->addWidget(log_group, 1);

    setCentralWidget(root);

    connect(run_button_, &QPushButton::clicked, this, &GuiMainWindow::OnRunClicked);
    connect(resume_button_, &QPushButton::clicked, this, &GuiMainWindow::OnResumeClicked);
    connect(stitch_button_, &QPushButton::clicked, this, &GuiMainWindow::OnStitchClicked);
    connect(open_output_button_, &QPushButton::clicked, this, &GuiMainWindow::OnOpenOutputClicked);
    connect(browse_image_button_, &QPushButton::clicked, this, &GuiMainWindow::OnBrowseImageClicked);
}

void GuiMainWindow::ApplyModernTheme() {
    setStyleSheet(
        "QMainWindow{background:#0f1115;color:#e8ecf1;}"
        "QGroupBox{border:1px solid #2a3040;border-radius:10px;margin-top:12px;font-weight:600;padding-top:10px;}"
        "QGroupBox::title{subcontrol-origin:margin;left:12px;padding:0 6px;color:#a8b3c7;}"
        "#HeaderCard{background:#171b24;border:1px solid #2a3040;border-radius:12px;}"
        "#AppTitle{font-size:24px;font-weight:700;color:#f4f6fa;}"
        "#AppSubtitle{font-size:13px;color:#95a2ba;}"
        "QLabel{color:#c5cede;}"
        "QLineEdit,QTextEdit,QPlainTextEdit,QComboBox,QSpinBox,QDoubleSpinBox{"
        "background:#141925;border:1px solid #2a3347;border-radius:8px;padding:6px;color:#e8ecf1;}"
        "QTextEdit,QPlainTextEdit{selection-background-color:#2f6df6;}"
        "QPushButton{border-radius:8px;padding:9px 14px;font-weight:600;}"
        "#PrimaryButton{background:#2f6df6;color:white;border:1px solid #2f6df6;}"
        "#PrimaryButton:hover{background:#4680ff;}"
        "#SecondaryButton{background:#1b2230;color:#d5deed;border:1px solid #34405a;}"
        "#SecondaryButton:hover{background:#242d40;}");
}

void GuiMainWindow::SetBusy(bool busy) {
    run_button_->setEnabled(!busy);
    resume_button_->setEnabled(!busy);
    stitch_button_->setEnabled(!busy);
    run_button_->setText(busy ? "Running..." : "Run Generation");
}

QString GuiMainWindow::ResolveDefaultConfigPath() const {
#ifdef AGENTIC_SOURCE_DIR
    return QString::fromUtf8(AGENTIC_SOURCE_DIR) + "/config/app_config.example.json";
#else
    return QCoreApplication::applicationDirPath() + "/../config/app_config.example.json";
#endif
}

QString GuiMainWindow::ResolveDefaultOutputDir() const {
#ifdef AGENTIC_SOURCE_DIR
    return QString::fromUtf8(AGENTIC_SOURCE_DIR) + "/outputs";
#else
    return QCoreApplication::applicationDirPath() + "/outputs";
#endif
}

void GuiMainWindow::AppendLogLine(const QString& line) {
    const QString stamped = QString("[%1] %2")
        .arg(QDateTime::currentDateTime().toString("HH:mm:ss"))
        .arg(line);
    log_output_->appendPlainText(stamped);
}

void GuiMainWindow::OnRunClicked() {
    const QString prompt = prompt_edit_->toPlainText().trimmed();
    if (prompt.isEmpty()) {
        AppendLogLine("Prompt is empty. Please enter a prompt.");
        return;
    }

    SetBusy(true);
    std::thread([this]() { RunInline(); }).detach();
}

void GuiMainWindow::OnResumeClicked() {
    try {
        const std::filesystem::path runs_dir =
            std::filesystem::path(output_dir_edit_->text().trimmed().toStdString()) / "runs";
        if (!std::filesystem::exists(runs_dir) || !std::filesystem::is_directory(runs_dir)) {
            AppendLogLine("No runs directory found under output dir.");
            return;
        }

        std::filesystem::file_time_type latest_time {};
        std::filesystem::path latest_path;
        bool found = false;
        for (const auto& entry : std::filesystem::directory_iterator(runs_dir)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") {
                continue;
            }
            const auto t = entry.last_write_time();
            if (!found || t > latest_time) {
                latest_time = t;
                latest_path = entry.path();
                found = true;
            }
        }
        if (!found) {
            AppendLogLine("No run state JSON found to resume.");
            return;
        }

        pending_resume_state_path_ = latest_path.string();
        AppendLogLine(QString("Resuming from state: %1").arg(QString::fromStdString(pending_resume_state_path_)));
        SetBusy(true);
        std::thread([this]() { RunInline(); }).detach();
    } catch (const std::exception& ex) {
        AppendLogLine(QString("[error] %1").arg(ex.what()));
    }
}

void GuiMainWindow::OnOpenOutputClicked() {
    QDesktopServices::openUrl(QUrl::fromLocalFile(output_dir_edit_->text().trimmed()));
}

void GuiMainWindow::OnBrowseImageClicked() {
    const QString selected = QFileDialog::getOpenFileName(
        this,
        "Choose Input Image",
        QDir::homePath(),
        "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
    if (!selected.isEmpty()) {
        image_path_edit_->setText(selected);
    }
}

void GuiMainWindow::OnStitchClicked() {
    stitch_button_->setEnabled(false);
    stitch_button_->setText("Stitching...");
    std::thread([this]() { RunStitchInline(); }).detach();
}

void GuiMainWindow::RunInline() {
    auto post_log = [this](const QString& msg) {
        QMetaObject::invokeMethod(this, [this, msg]() { AppendLogLine(msg); }, Qt::QueuedConnection);
    };
    auto post_busy = [this](bool busy) {
        QMetaObject::invokeMethod(this, [this, busy]() { SetBusy(busy); }, Qt::QueuedConnection);
    };

    try {
        std::string resume_state_path = pending_resume_state_path_;
        pending_resume_state_path_.clear();

        PromptParams params;
        params.mode = mode_combo_->currentText().trimmed().toStdString();
        params.prompt = prompt_edit_->toPlainText().trimmed().toStdString();
        params.negative_prompt = negative_edit_->toPlainText().trimmed().toStdString();
        params.image_path = image_path_edit_->text().trimmed().toStdString();
        params.seed = seed_spin_->value();
        if (params.seed.has_value() && *params.seed == 0) {
            std::random_device rd;
            std::mt19937 rng(rd());
            std::uniform_int_distribution<int> dist(1, 999999999);
            params.seed = dist(rng);
            post_log(QString("Using randomized seed: %1").arg(*params.seed));
        }

        params.steps = steps_spin_->value();
        params.cfg = cfg_spin_->value();
        params.width = width_spin_->value();
        params.height = height_spin_->value();
        params.frames = frames_spin_->value();
        params.fps = fps_spin_->value();
        params.denoise = denoise_spin_->value();
        params.ti2v_segment_count = ti2v_segment_spin_->value();
        params.ti2v_overlap_frames = ti2v_overlap_spin_->value();

        const int timeout_seconds = timeout_spin_->value();
        const int poll_seconds = poll_spin_->value();

        const std::string config_path = config_path_edit_->text().trimmed().toStdString();
        const std::string output_dir = output_dir_edit_->text().trimmed().toStdString();

        int resume_start_segment = 0;
        json run_state;
        std::filesystem::path run_state_path;
        bool is_resume = false;

        auto save_run_state = [&]() {
            if (run_state_path.empty()) {
                return;
            }
            std::ofstream out(run_state_path, std::ios::binary);
            if (!out.is_open()) {
                throw std::runtime_error("Unable to write run state: " + run_state_path.string());
            }
            out << run_state.dump(2);
        };

        if (!resume_state_path.empty()) {
            std::ifstream in(resume_state_path, std::ios::binary);
            if (!in.is_open()) {
                throw std::runtime_error("Unable to open resume state: " + resume_state_path);
            }
            run_state = json::parse(in, nullptr, true);
            run_state_path = resume_state_path;
            is_resume = true;

            params.mode = run_state.value("mode", params.mode);
            params.prompt = run_state.value("prompt", params.prompt);
            params.negative_prompt = run_state.value("negative_prompt", params.negative_prompt);
            params.image_path = run_state.value("image_path", params.image_path);
            if (run_state.contains("seed")) { params.seed = run_state["seed"].get<int>(); }
            if (run_state.contains("steps")) { params.steps = run_state["steps"].get<int>(); }
            if (run_state.contains("cfg")) { params.cfg = run_state["cfg"].get<double>(); }
            if (run_state.contains("width")) { params.width = run_state["width"].get<int>(); }
            if (run_state.contains("height")) { params.height = run_state["height"].get<int>(); }
            if (run_state.contains("frames")) { params.frames = run_state["frames"].get<int>(); }
            if (run_state.contains("fps")) { params.fps = run_state["fps"].get<double>(); }
            if (run_state.contains("denoise")) { params.denoise = run_state["denoise"].get<double>(); }
            params.ti2v_segment_count = run_state.value("ti2v_segment_count", params.ti2v_segment_count);
            params.ti2v_overlap_frames = run_state.value("ti2v_overlap_frames", params.ti2v_overlap_frames);

            if (!run_state.contains("segments") || !run_state["segments"].is_array()) {
                throw std::runtime_error("Resume state missing valid segments list.");
            }
            const auto& segments = run_state["segments"];
            resume_start_segment = static_cast<int>(segments.size());
            for (int i = 0; i < static_cast<int>(segments.size()); ++i) {
                const std::string status = segments[i].value("status", "pending");
                if (status != "done") {
                    resume_start_segment = i;
                    break;
                }
            }
            if (resume_start_segment >= static_cast<int>(segments.size())) {
                post_log("All segments already marked done in state file.");
                post_busy(false);
                return;
            }
            post_log(QString("Resume point: segment %1").arg(resume_start_segment + 1));
        }

        post_log(QString("Starting inline generation run (mode: %1)...")
                     .arg(QString::fromStdString(params.mode)));

        if (params.mode == "i2i" && params.image_path.empty()) {
            throw std::runtime_error("i2i mode requires an input image. Use the Input Image field.");
        }
        if (params.mode == "i2i" && !params.image_path.empty()) {
            const QFileInfo input_image(QString::fromStdString(params.image_path));
            if (!input_image.exists() || !input_image.isFile()) {
                throw std::runtime_error(
                    "i2i input image is missing or not a file: " + params.image_path +
                    " (if you deleted it from the output folder, browse to another image).");
            }
        }
        if (params.mode == "ti2v") {
            if (params.ti2v_segment_count < 1) {
                throw std::runtime_error("TI2V segments must be >= 1.");
            }
            if (params.ti2v_overlap_frames < 0) {
                throw std::runtime_error("TI2V overlap must be >= 0.");
            }
            if (params.frames.has_value() && *params.frames > 0 &&
                params.ti2v_overlap_frames >= *params.frames) {
                throw std::runtime_error("TI2V overlap must be less than Frames (or Frames must be > 0).");
            }
        } else {
            // Keep non-ti2v runs unaffected even if the widgets are changed.
            params.ti2v_segment_count = 1;
            params.ti2v_overlap_frames = 0;
        }

        AppConfig config = ConfigService::LoadFromJsonFile(config_path);
        const QFileInfo config_info(QString::fromStdString(config_path));
        const QString config_dir = config_info.absoluteDir().absolutePath();

        auto to_absolute = [&](const std::string& p) -> std::string {
            const QString path = QString::fromStdString(p);
            if (QFileInfo(path).isAbsolute()) {
                return p;
            }
#ifdef AGENTIC_SOURCE_DIR
            const QString source_candidate = QString::fromUtf8(AGENTIC_SOURCE_DIR) + "/" + path;
            if (QFileInfo::exists(source_candidate) || QFileInfo(source_candidate).isDir()) {
                return source_candidate.toStdString();
            }
#endif
            return (config_dir + "/" + path).toStdString();
        };

        config.workflow_templates_dir = to_absolute(config.workflow_templates_dir);
        config.output_dir = to_absolute(config.output_dir);

        const std::string workflow_path = WorkflowRepository::ResolveTemplatePath(config, params.mode);
        post_log(QString("Workflow template: %1").arg(QString::fromStdString(workflow_path)));

        ComfyClient comfy(config);

        JobQueue::ExecuteSingle([&]() {
            const std::string enhanced = PromptManager::EnhanceWithFallback(config, params.prompt, params.mode);
            params.prompt = enhanced;

            const int segments = (params.mode == "ti2v") ? std::max(1, params.ti2v_segment_count) : 1;
            if (!is_resume) {
                const QString run_id = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss_zzz");
                const std::filesystem::path runs_dir = std::filesystem::path(output_dir) / "runs";
                std::filesystem::create_directories(runs_dir);
                run_state_path = runs_dir / ("run_" + run_id.toStdString() + ".json");
                run_state = json::object();
                run_state["run_id"] = run_id.toStdString();
                run_state["created_at"] = QDateTime::currentDateTime().toString(Qt::ISODate).toStdString();
                run_state["mode"] = params.mode;
                run_state["prompt"] = params.prompt;
                run_state["negative_prompt"] = params.negative_prompt;
                run_state["image_path"] = params.image_path;
                if (params.seed.has_value()) { run_state["seed"] = *params.seed; }
                if (params.steps.has_value()) { run_state["steps"] = *params.steps; }
                if (params.cfg.has_value()) { run_state["cfg"] = *params.cfg; }
                if (params.width.has_value()) { run_state["width"] = *params.width; }
                if (params.height.has_value()) { run_state["height"] = *params.height; }
                if (params.frames.has_value()) { run_state["frames"] = *params.frames; }
                if (params.fps.has_value()) { run_state["fps"] = *params.fps; }
                if (params.denoise.has_value()) { run_state["denoise"] = *params.denoise; }
                run_state["ti2v_segment_count"] = params.ti2v_segment_count;
                run_state["ti2v_overlap_frames"] = params.ti2v_overlap_frames;
                run_state["segments"] = json::array();
                for (int i = 0; i < segments; ++i) {
                    run_state["segments"].push_back({
                        {"index", i},
                        {"status", "pending"},
                        {"prompt_id", ""},
                        {"output_file", ""},
                        {"error", ""}
                    });
                }
                save_run_state();
                post_log(QString("Run state saved: %1").arg(QString::fromStdString(run_state_path.string())));
            }

            if (params.mode == "ti2v" && params.ti2v_overlap_frames > 0) {
                post_log(QString("TI2V overlap = %1 frames (stitch/trim in post; not applied automatically).")
                             .arg(params.ti2v_overlap_frames));
            }

            const int start_seg = is_resume ? resume_start_segment : 0;
            for (int seg = start_seg; seg < segments; ++seg) {
                try {
                    post_log(QString("--- Segment %1 / %2 ---").arg(seg + 1).arg(segments));
                    run_state["segments"][seg]["status"] = "running";
                    run_state["segments"][seg]["error"] = "";
                    save_run_state();

                    WorkflowPatchOptions patch = WorkflowPatcher::FromPromptParams(params);
                    if (segments > 1) {
                        const QString ts = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss");
                        patch.output_filename_prefix =
                            (QString("run_") + ts + QString("_seg%1").arg(seg + 1, 2, 10, QChar('0'))).toStdString();
                        post_log(QString("VHS filename_prefix: %1")
                                     .arg(QString::fromStdString(patch.output_filename_prefix)));
                    }

                    const std::string template_json = WorkflowRepository::LoadTemplate(config, params.mode);
                    const std::string patched_json = WorkflowPatcher::Apply(template_json, patch);
                    const std::string prompt_json = WorkflowSubmitNormalizer::ToPromptJson(patched_json);
                    const std::string prompt_id = comfy.SubmitPrompt(prompt_json);
                    post_log(QString("Submitted prompt_id: %1").arg(QString::fromStdString(prompt_id)));
                    run_state["segments"][seg]["prompt_id"] = prompt_id;
                    save_run_state();

                    const auto started = std::chrono::steady_clock::now();
                    while (!comfy.IsPromptFinished(prompt_id)) {
                        if (timeout_seconds > 0) {
                            const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                                std::chrono::steady_clock::now() - started).count();
                            if (elapsed >= timeout_seconds) {
                                throw std::runtime_error("Timed out waiting for prompt completion.");
                            }
                        }
                        std::this_thread::sleep_for(std::chrono::seconds(poll_seconds));
                    }
                    post_log(QString("Prompt finished: %1").arg(QString::fromStdString(prompt_id)));

                    std::string empty_hint;
                    const auto files = comfy.GetPromptOutputFiles(prompt_id, &empty_hint);
                    if (files.empty()) {
                        throw std::runtime_error(std::string("No downloadable outputs found (mode: ") + params.mode +
                                                 "). " + empty_hint);
                    }
                    std::filesystem::create_directories(output_dir);
                    for (const auto& f : files) {
                        const std::filesystem::path out_path = std::filesystem::path(output_dir) / f.filename;
                        comfy.DownloadOutputFile(f, out_path.string());
                        post_log(QString("Downloaded: %1").arg(QString::fromStdString(out_path.string())));
                        if (f.filename.size() >= 4 &&
                            (f.filename.substr(f.filename.size() - 4) == ".mp4" ||
                             f.filename.substr(f.filename.size() - 4) == ".gif")) {
                            run_state["segments"][seg]["output_file"] = out_path.string();
                        }
                    }
                    run_state["segments"][seg]["status"] = "done";
                    run_state["segments"][seg]["done_at"] =
                        QDateTime::currentDateTime().toString(Qt::ISODate).toStdString();
                    save_run_state();
                } catch (const std::exception& seg_ex) {
                    run_state["segments"][seg]["status"] = "failed";
                    run_state["segments"][seg]["error"] = seg_ex.what();
                    run_state["status"] = "failed";
                    run_state["failed_at"] = QDateTime::currentDateTime().toString(Qt::ISODate).toStdString();
                    save_run_state();
                    throw;
                }
            }
            run_state["status"] = "done";
            run_state["completed_at"] = QDateTime::currentDateTime().toString(Qt::ISODate).toStdString();
            save_run_state();
        });

        post_log("Run completed successfully.");
    } catch (const std::exception& ex) {
        post_log(QString("[error] %1").arg(ex.what()));
    }
    post_busy(false);
}

void GuiMainWindow::RunStitchInline() {
    auto post_log = [this](const QString& msg) {
        QMetaObject::invokeMethod(this, [this, msg]() { AppendLogLine(msg); }, Qt::QueuedConnection);
    };
    auto post_done = [this]() {
        QMetaObject::invokeMethod(this, [this]() {
            stitch_button_->setEnabled(true);
            stitch_button_->setText("Stitch Segments");
        }, Qt::QueuedConnection);
    };

    try {
        QString scriptPath;
        QString configPath;
#ifdef AGENTIC_SOURCE_DIR
        scriptPath = QString::fromUtf8(AGENTIC_SOURCE_DIR) + "/tools/stitch_segments.ps1";
        configPath = QString::fromUtf8(AGENTIC_SOURCE_DIR) + "/tools/stitch_config.example.json";
#else
        scriptPath = QCoreApplication::applicationDirPath() + "/../tools/stitch_segments.ps1";
        configPath = QCoreApplication::applicationDirPath() + "/../tools/stitch_config.example.json";
#endif

        if (!QFileInfo::exists(scriptPath)) {
            throw std::runtime_error(("Stitch script not found: " + scriptPath).toStdString());
        }
        if (!QFileInfo::exists(configPath)) {
            throw std::runtime_error(("Stitch config not found: " + configPath).toStdString());
        }

        const QString outputDir = output_dir_edit_->text().trimmed();
        post_log(QString("Starting stitch with config: %1").arg(configPath));
        post_log(QString("Input dir override: %1").arg(outputDir));

        QProcess process;
        process.setProgram("powershell");
        process.setArguments({
            "-NoProfile",
            "-ExecutionPolicy", "Bypass",
            "-File", scriptPath,
            "-ConfigPath", configPath,
            "-InputDir", outputDir,
            "-OverlapFrames", QString::number(ti2v_overlap_spin_->value())
        });
        process.start();
        if (!process.waitForStarted(5000)) {
            throw std::runtime_error("Failed to start PowerShell stitch process.");
        }
        process.waitForFinished(-1);

        const QString stdOut = QString::fromLocal8Bit(process.readAllStandardOutput());
        const QString stdErr = QString::fromLocal8Bit(process.readAllStandardError());
        for (const QString& line : stdOut.split('\n', Qt::SkipEmptyParts)) {
            post_log(line.trimmed());
        }
        for (const QString& line : stdErr.split('\n', Qt::SkipEmptyParts)) {
            post_log(QString("[stitch stderr] %1").arg(line.trimmed()));
        }

        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            throw std::runtime_error(
                ("Stitch process failed with exit code " + std::to_string(process.exitCode())).c_str());
        }
        post_log("Stitch completed successfully.");
    } catch (const std::exception& ex) {
        post_log(QString("[error] %1").arg(ex.what()));
    }
    post_done();
}
