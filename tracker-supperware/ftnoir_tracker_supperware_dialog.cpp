#include "ftnoir_tracker_supperware.h"
#include "options/tie.hpp"

#include <RtMidi.h>

#include <QString>

dialog_supperware::dialog_supperware()
{
    ui.setupUi(this);

    connect(ui.buttonBox, &QDialogButtonBox::accepted, this, &dialog_supperware::do_ok);
    connect(ui.buttonBox, &QDialogButtonBox::rejected, this, &dialog_supperware::do_cancel);
    connect(ui.btnRefreshPorts, &QPushButton::clicked, this, &dialog_supperware::refresh_ports);

    refresh_ports();

    ui.comboOutputRate->clear();
    ui.comboOutputRate->addItem(tr("50 Hz"));
    ui.comboOutputRate->addItem(tr("100 Hz"));

    tie_setting(s.midi_in_port_name, ui.comboMidiIn);
    tie_setting(s.output_rate_index, ui.comboOutputRate);

    tie_setting(s.EnableYaw, ui.enableYaw);
    tie_setting(s.EnablePitch, ui.enablePitch);
    tie_setting(s.EnableRoll, ui.enableRoll);
    tie_setting(s.EnableX, ui.enableX);
    tie_setting(s.EnableY, ui.enableY);
    tie_setting(s.EnableZ, ui.enableZ);

    tie_setting(s.InvertYaw, ui.invertYaw);
    tie_setting(s.InvertPitch, ui.invertPitch);
    tie_setting(s.InvertRoll, ui.invertRoll);
    tie_setting(s.InvertX, ui.invertX);
    tie_setting(s.InvertY, ui.invertY);
    tie_setting(s.InvertZ, ui.invertZ);
}

void dialog_supperware::refresh_ports()
{
    const QString prev = ui.comboMidiIn->currentText();

    ui.comboMidiIn->clear();

    try
    {
        RtMidiIn probe;
        const unsigned n = probe.getPortCount();
        for (unsigned i = 0; i < n; ++i)
        {
            const QString name = QString::fromStdString(probe.getPortName(i));
            ui.comboMidiIn->addItem(name);
        }
    }
    catch (RtMidiError& e)
    {
        ui.comboMidiIn->addItem(QString::fromUtf8(e.what()));
    }

    if (!prev.isEmpty())
    {
        const int ix = ui.comboMidiIn->findText(prev);
        if (ix >= 0)
            ui.comboMidiIn->setCurrentIndex(ix);
    }
}

void dialog_supperware::do_ok()
{
    s.b->save();
    close();
}

void dialog_supperware::do_cancel()
{
    close();
}
