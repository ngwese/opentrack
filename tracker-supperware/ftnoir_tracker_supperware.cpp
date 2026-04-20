#include "ftnoir_tracker_supperware.h"
#include "api/plugin-api.hpp"
#include "compat/math-imports.hpp"

#include <RtMidi.h>

#include <QCoreApplication>
#include <QDebug>
#include <QString>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

/** Same quaternion→Tait–Bryan convention as compat/dquat.hpp::Quat::to_euler (radians). */
void quat_wxyz_to_ypr_rad(float w, float x, float y, float z, float& yaw, float& pitch, float& roll)
{
    constexpr float eps = 1e-6f;
    const float len = std::sqrt(w * w + x * x + y * y + z * z);
    const float inv = (len >= eps) ? (1.f / len) : 1.f;
    w *= inv;
    x *= inv;
    y *= inv;
    z *= inv;

    const float xx = x * x, xy = x * y, xz = x * z, xw = x * w;
    const float yy = y * y, yz = y * z, yw = y * w;
    const float zz = z * z, zw = z * w;

    float s = -2.f * (yz - xw);
    s = std::max(-1.f, std::min(1.f, s));

    pitch = std::asin(s);
    yaw = std::atan2(2.f * (xz + yw), 1.f - 2.f * (xx + yy));
    roll = std::atan2(2.f * (xy + zw), 1.f - 2.f * (xx + zz));
}

QString hex_bytes(const uint8_t* p, size_t len)
{
    QString r;
    for (size_t i = 0; i < len; ++i)
    {
        if (i)
            r += QLatin1Char(' ');
        r += QString::asprintf("%02X", static_cast<unsigned>(p[i]));
    }
    return r;
}

QString hex_bytes(const std::vector<unsigned char>& v)
{
    return hex_bytes(reinterpret_cast<const uint8_t*>(v.data()), v.size());
}

} // namespace

namespace otr_supperware_detail {

struct supperware_listener final : Tracker::Listener
{
    supperware_tracker* t = nullptr;

    void trackerOrientation(float yawRadian, float pitchRadian, float rollRadian) override
    {
        qDebug() << "[supperware-listener] trackerOrientation (rad) yaw pitch roll:" << yawRadian << pitchRadian
                 << rollRadian;
        if (!t)
            return;
        QMutexLocker lock(&t->pose_mtx);
        t->yaw_rad = yawRadian;
        t->pitch_rad = pitchRadian;
        t->roll_rad = rollRadian;
        t->have_pose = true;
    }

    void trackerOrientationQ(float qw, float qx, float qy, float qz) override
    {
        qDebug() << "[supperware-listener] trackerOrientationQ qw qx qy qz:" << qw << qx << qy << qz;
        if (!t)
            return;
        float yaw = 0.f, pitch = 0.f, roll = 0.f;
        quat_wxyz_to_ypr_rad(qw, qx, qy, qz, yaw, pitch, roll);
        // Supperware’s quaternion frame does not match OpenTrack’s yaw/pitch/roll axes: left/right head
        // motion was driving roll (view-axis) instead of yaw; swap yaw ↔ roll to align with device motion.
        std::swap(yaw, roll);
        QMutexLocker lock(&t->pose_mtx);
        t->yaw_rad = yaw;
        t->pitch_rad = pitch;
        t->roll_rad = roll;
        t->have_pose = true;
    }

    void trackerOrientationM(float* matrix) override
    {
        if (matrix)
            qDebug() << "[supperware-listener] trackerOrientationM (row-major 3x3):" << matrix[0] << matrix[1]
                     << matrix[2] << matrix[3] << matrix[4] << matrix[5] << matrix[6] << matrix[7] << matrix[8];
        else
            qDebug() << "[supperware-listener] trackerOrientationM (null matrix pointer)";
    }

    void trackerCompassStateChanged(Tracker::CompassState compassState) override
    {
        qDebug() << "[supperware-listener] trackerCompassStateChanged:" << static_cast<int>(compassState);
    }

    void trackerConnectionChanged(const Tracker::State& state) override
    {
        qDebug() << "[supperware-listener] trackerConnectionChanged rightEarChirality:" << state.rightEarChirality
                 << "compassOn:" << state.compassOn << "compassSlowCorrection:" << state.compassSlowCorrection
                 << "gestureShakeToZero:" << state.gestureShakeToZero << "pullSpeed:" << state.pullSpeed
                 << "travelMode:" << static_cast<int>(state.travelMode)
                 << "compassState:" << static_cast<int>(state.compassState);
    }

    void trackerGyroCalibrated() override { qDebug() << "[supperware-listener] trackerGyroCalibrated"; }
};

static unsigned find_in_port_index(const QString& name)
{
    if (name.isEmpty())
        return ~0u;
    try
    {
        RtMidiIn probe;
        const std::string want = name.toStdString();
        const unsigned n = probe.getPortCount();
        for (unsigned i = 0; i < n; ++i)
        {
            if (probe.getPortName(i) == want)
                return i;
        }
    }
    catch (RtMidiError&)
    {}
    return ~0u;
}

static unsigned find_out_port_index(const QString& name)
{
    if (name.isEmpty())
        return ~0u;
    try
    {
        RtMidiOut probe;
        const std::string want = name.toStdString();
        const unsigned n = probe.getPortCount();
        for (unsigned i = 0; i < n; ++i)
        {
            if (probe.getPortName(i) == want)
                return i;
        }
    }
    catch (RtMidiError&)
    {}
    return ~0u;
}

} // namespace otr_supperware_detail

void supperware_tracker::midi_in_cb(double, std::vector<unsigned char>* msg, void* user_data)
{
    auto* self = static_cast<supperware_tracker*>(user_data);
    if (!self || !msg)
        return;

    qDebug() << "[supperware-midi] IN raw MIDI bytes (" << msg->size() << "):" << hex_bytes(*msg);

    if (msg->size() < 4)
        return;
    if (msg->front() != 0xF0)
    {
        qDebug() << "[supperware-midi] IN skipped (not SysEx, status" << QString::asprintf("0x%02X", msg->front()) << ")";
        return;
    }
    if (msg->back() != 0xF7)
    {
        qDebug() << "[supperware-midi] IN SysEx missing trailing 0xF7 (last byte"
                 << QString::asprintf("0x%02X", msg->back()) << ")";
        return;
    }

    std::vector<uint8_t> inner;
    inner.resize(msg->size() > 2 ? msg->size() - 2 : 0);
    for (size_t i = 1; i + 1 < msg->size(); ++i)
        inner[i - 1] = msg->at(static_cast<int>(i));

    qDebug() << "[supperware-midi] IN SysEx payload (F0/F7 stripped, length" << inner.size() << "):" << hex_bytes(inner.data(), inner.size());

    if (inner.empty())
        return;

    const bool handled = self->tracker_proto.processSysex(inner.data(), inner.size());
    if (!handled)
        qDebug() << "[supperware-midi] IN SysEx not handled by Tracker::processSysex (inner len" << inner.size()
                 << "):" << hex_bytes(inner.data(), inner.size());
}

supperware_tracker::supperware_tracker() :
    listener(std::make_unique<otr_supperware_detail::supperware_listener>())
{
    listener->t = this;
    tracker_proto.setListener(listener.get());
}

supperware_tracker::~supperware_tracker()
{
    close_midi();
}

void supperware_tracker::close_midi()
{
    if (midi_out && midi_out->isPortOpen())
    {
        uint8_t buf[32]{};
        const size_t n = tracker_proto.turnOffMessage(buf);
        qDebug() << "[supperware-midi] OUT SysEx (turn off):" << hex_bytes(buf, n);
        try
        {
            midi_out->sendMessage(buf, n);
        }
        catch (RtMidiError&)
        {}
        midi_out->closePort();
    }
    if (midi_in && midi_in->isPortOpen())
    {
        try
        {
            midi_in->cancelCallback();
        }
        catch (RtMidiError&)
        {}
        midi_in->closePort();
    }
    midi_out.reset();
    midi_in.reset();
}

bool supperware_tracker::send_sysex_buffer(const uint8_t* buf, const size_t len)
{
    if (!midi_out || !midi_out->isPortOpen())
        return false;
    qDebug() << "[supperware-midi] OUT SysEx:" << hex_bytes(buf, len);
    try
    {
        midi_out->sendMessage(buf, len);
    }
    catch (RtMidiError& e)
    {
        qDebug() << "[supperware-midi] OUT send failed:" << e.what();
        return false;
    }
    return true;
}

module_status supperware_tracker::start_tracker(QFrame*)
{
    close_midi();

    const unsigned in_idx = otr_supperware_detail::find_in_port_index(s.midi_in_port_name());
    if (in_idx == ~0u)
        return error(QCoreApplication::translate("supperware_tracker",
                                                 "Select a MIDI input port for the Supperware Head Tracker in the "
                                                 "tracker settings."));

    unsigned out_idx = otr_supperware_detail::find_out_port_index(s.midi_in_port_name());
    if (out_idx == ~0u)
        out_idx = in_idx;

    try
    {
        midi_in = std::make_unique<RtMidiIn>();
        midi_out = std::make_unique<RtMidiOut>();
    }
    catch (RtMidiError& e)
    {
        return error(QString::fromUtf8(e.what()));
    }

    midi_in->ignoreTypes(false, true, true);

    try
    {
        if (out_idx >= midi_out->getPortCount())
        {
            close_midi();
            return error(QCoreApplication::translate("supperware_tracker",
                                                     "MIDI output port index is invalid. Try refreshing the device "
                                                     "list."));
        }

        // Open input first so the receive path is ready before we configure the device.
        midi_in->setCallback(&supperware_tracker::midi_in_cb, this);
        midi_in->openPort(in_idx);
        midi_out->openPort(out_idx);
    }
    catch (RtMidiError& e)
    {
        close_midi();
        return error(QString::fromUtf8(e.what()));
    }

    // Protocol PDF (2026): wait ~1 ms between System Exclusive frames so the device can process.
    constexpr int k_sysex_gap_ms = 2;

    uint8_t buf[32]{};

    // "Instant gratification" / enable streaming — must run before optional readback; uses RESET
    // in parameter 0 per PDF examples (0x48 @ 50 Hz, 0x68 @ 100 Hz).
    const bool use_100hz = s.output_rate_index() == 1;
    size_t n = tracker_proto.turnOnMessage(buf, Tracker::AngleMode::YPR, use_100hz);
    if (!send_sysex_buffer(buf, n))
    {
        close_midi();
        return error(
            QCoreApplication::translate("supperware_tracker", "Could not send MIDI start command to the head tracker."));
    }

    QThread::msleep(k_sysex_gap_ms);

    n = tracker_proto.readbackMessage(buf);
    if (!send_sysex_buffer(buf, n))
    {
        close_midi();
        return error(QCoreApplication::translate("supperware_tracker",
                                                 "Could not send MIDI readback to the head tracker."));
    }

    QThread::msleep(k_sysex_gap_ms);

    return status_ok();
}

void supperware_tracker::data(double* data)
{
    float yr = 0.f;
    float pr = 0.f;
    float rr = 0.f;
    bool have = false;
    {
        QMutexLocker lock(&pose_mtx);
        yr = yaw_rad;
        pr = pitch_rad;
        rr = roll_rad;
        have = have_pose;
    }

    qDebug() << "[supperware-data] yr pr rr (rad):" << yr << pr << rr << "have_pose:" << have;

    constexpr double rad_to_deg = 180.0 / 3.1415926535897932384626433832795;

    double yaw_deg = have ? static_cast<double>(yr) * rad_to_deg : 0.;
    double pitch_deg = have ? static_cast<double>(pr) * rad_to_deg : 0.;
    double roll_deg = have ? static_cast<double>(rr) * rad_to_deg : 0.;

    yaw_deg = std::clamp(yaw_deg, -180., 180.);
    pitch_deg = std::clamp(pitch_deg, -180., 180.);
    roll_deg = std::clamp(roll_deg, -180., 180.);

    const struct
    {
        double& place;
        double input;
        bool enable;
        bool sign;
    }
        spec[] = {
            { data[TX], 0., bool(s.EnableX), bool(s.InvertX) },
            { data[TY], 0., bool(s.EnableY), bool(s.InvertY) },
            { data[TZ], 0., bool(s.EnableZ), bool(s.InvertZ) },
            { data[Yaw], yaw_deg, bool(s.EnableYaw), bool(s.InvertYaw) },
            { data[Pitch], pitch_deg, bool(s.EnablePitch), bool(s.InvertPitch) },
            { data[Roll], roll_deg, bool(s.EnableRoll), bool(s.InvertRoll) },
        };

    for (auto& k : spec)
        k.place = (k.sign ? -1. : 1.) * (k.enable ? k.input : 0.);
}

bool supperware_tracker::center()
{
    uint8_t buf[16]{};
    const size_t n = tracker_proto.zeroMessage(buf);
    return send_sysex_buffer(buf, n);
}

OPENTRACK_DECLARE_TRACKER(supperware_tracker, dialog_supperware, supperware_metadata)
