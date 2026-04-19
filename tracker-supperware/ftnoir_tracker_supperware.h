#pragma once

#include "api/plugin-api.hpp"
#include "ftnoir_tracker_supperware_settings.h"
#include "third_party/supperware/Tracker.h"
#include "ui_ftnoir_supperware_controls.h"

#include <QMutex>
#include <memory>

namespace otr_supperware_detail {
struct supperware_listener;
}

class RtMidiIn;
class RtMidiOut;

class supperware_tracker final : public ITracker
{
public:
    supperware_tracker();
    ~supperware_tracker() override;

    module_status start_tracker(QFrame*) override;
    void data(double* data) override;
    bool center() override;

private:
    friend struct otr_supperware_detail::supperware_listener;

    static void midi_in_cb(double stamp, std::vector<unsigned char>* msg, void* user_data);

    void close_midi();
    bool send_sysex_buffer(const uint8_t* buf, size_t len);

    supperware_settings s;
    Tracker tracker_proto;
    std::unique_ptr<otr_supperware_detail::supperware_listener> listener;

    std::unique_ptr<RtMidiIn> midi_in;
    std::unique_ptr<RtMidiOut> midi_out;

    QMutex pose_mtx;
    float yaw_rad = 0.f;
    float pitch_rad = 0.f;
    float roll_rad = 0.f;
    bool have_pose = false;
};

class dialog_supperware final : public ITrackerDialog
{
    Q_OBJECT

public:
    dialog_supperware();
    void register_tracker(ITracker*) override {}
    void unregister_tracker() override {}

private slots:
    void do_ok();
    void do_cancel();
    void refresh_ports();

private:
    Ui::UICSupperwareControls ui;
    supperware_settings s;
};

class supperware_metadata final : public Metadata
{
    Q_OBJECT

    QString name() override { return tr("Supperware Head Tracker 1"); }
    QIcon icon() override { return QIcon(":/images/opentrack.png"); }
};
