/* Supperware Head Tracker 1 — options bundle */

#pragma once

#include "options/options.hpp"

using namespace options;

struct supperware_settings : opts
{
    value<QString> midi_in_port_name;
    /** 0 = 50 Hz, 1 = 100 Hz (combo box currentIndex). Default 1. */
    value<int> output_rate_index;

    value<bool> EnableRoll, EnablePitch, EnableYaw, EnableX, EnableY, EnableZ;
    value<bool> InvertRoll, InvertPitch, InvertYaw, InvertX, InvertY, InvertZ;

    supperware_settings() :
        opts("supperware-tracker"),
        midi_in_port_name(b, "midi-in-port-name", ""),
        output_rate_index(b, "output-rate-index", 1),
        EnableRoll(b, "enable-roll", true),
        EnablePitch(b, "enable-pitch", true),
        EnableYaw(b, "enable-yaw", true),
        EnableX(b, "enable-x", false),
        EnableY(b, "enable-y", false),
        EnableZ(b, "enable-z", false),
        InvertRoll(b, "invert-roll", false),
        InvertPitch(b, "invert-pitch", false),
        InvertYaw(b, "invert-yaw", false),
        InvertX(b, "invert-x", false),
        InvertY(b, "invert-y", false),
        InvertZ(b, "invert-z", false)
    {}
};
