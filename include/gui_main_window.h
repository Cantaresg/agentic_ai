#pragma once

#include <QMainWindow>
#include <string>

class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTextEdit;

class GuiMainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit GuiMainWindow(QWidget* parent = nullptr);

private slots:
    void OnRunClicked();
    void OnResumeClicked();
    void OnOpenOutputClicked();
    void OnBrowseImageClicked();
    void OnStitchClicked();

private:
    void BuildUi();
    void ApplyModernTheme();
    void SetBusy(bool busy);
    QString ResolveDefaultConfigPath() const;
    QString ResolveDefaultOutputDir() const;
    void RunInline();
    void RunStitchInline();
    void AppendLogLine(const QString& line);

    QComboBox* mode_combo_ = nullptr;
    QTextEdit* prompt_edit_ = nullptr;
    QTextEdit* negative_edit_ = nullptr;
    QSpinBox* seed_spin_ = nullptr;
    QSpinBox* steps_spin_ = nullptr;
    QDoubleSpinBox* cfg_spin_ = nullptr;
    QSpinBox* width_spin_ = nullptr;
    QSpinBox* height_spin_ = nullptr;
    QSpinBox* frames_spin_ = nullptr;
    QDoubleSpinBox* fps_spin_ = nullptr;
    QDoubleSpinBox* denoise_spin_ = nullptr;
    QSpinBox* ti2v_segment_spin_ = nullptr;
    QSpinBox* ti2v_overlap_spin_ = nullptr;
    QSpinBox* timeout_spin_ = nullptr;
    QSpinBox* poll_spin_ = nullptr;
    QLineEdit* config_path_edit_ = nullptr;
    QLineEdit* output_dir_edit_ = nullptr;
    QLineEdit* image_path_edit_ = nullptr;
    QPlainTextEdit* log_output_ = nullptr;
    QPushButton* run_button_ = nullptr;
    QPushButton* resume_button_ = nullptr;
    QPushButton* stitch_button_ = nullptr;
    QPushButton* open_output_button_ = nullptr;
    QPushButton* browse_image_button_ = nullptr;
    std::string pending_resume_state_path_;
};
