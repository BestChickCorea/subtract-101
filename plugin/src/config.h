/* SPDX-License-Identifier: MPL-2.0 */
/* CPLUG's settings for Subtract 101 (included before every source, see CMakeLists.txt) */
#ifndef S101_CONFIG_H
#define S101_CONFIG_H

#define CPLUG_IS_INSTRUMENT    1
#if defined(__APPLE__) || defined(_WIN32)
#define CPLUG_WANT_GUI         1
#else
#define CPLUG_WANT_GUI         0   /* (Linux: no window yet; the sound, the parameters and the project work) */
#endif
#define CPLUG_GUI_RESIZABLE    0
#define CPLUG_WANT_MIDI_INPUT  1
#define CPLUG_WANT_MIDI_OUTPUT 0

#define CPLUG_COMPANY_NAME   "BestChickCorea"
#define CPLUG_COMPANY_EMAIL  ""
#define CPLUG_PLUGIN_NAME    "Subtract 101"
#define CPLUG_PLUGIN_URI     "https://github.com/BestChickCorea/subtract-101"
#ifndef CPLUG_PLUGIN_VERSION
#define CPLUG_PLUGIN_VERSION "0.1.0"
#endif

#define CPLUG_VST3_CATEGORIES "Instrument|Synth"
#define CPLUG_VST3_TUID_COMPONENT  'S101', 'Bcco', 'Comp', 1
#define CPLUG_VST3_TUID_CONTROLLER 'S101', 'Bcco', 'Edit', 1

#define CPLUG_AUV2_VIEW_CLASS     Subtract101AUView
#define CPLUG_AUV2_VIEW_CLASS_STR "Subtract101AUView"

#define CPLUG_CLAP_ID          "io.github.bestchickcorea.subtract101"
#define CPLUG_CLAP_DESCRIPTION "A subtractive synthesizer that teaches sound design: the Subtract 101 firmware for the M-VAVE FM-1"
#define CPLUG_CLAP_FEATURES    CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, CLAP_PLUGIN_FEATURE_STEREO

#endif
