# SPDX-License-Identifier: GPL-3.0-or-later
include(../common.pri)
TARGET = tst_voicerecorder
CONFIG += link_pkgconfig
# a missing GStreamer must fail the build loudly, never look like a pass
!packagesExist(gstreamer-app-1.0): error("tst_voicerecorder needs gstreamer-app-1.0 development files")
PKGCONFIG += gstreamer-1.0 gstreamer-app-1.0
SOURCES += tst_voicerecorder.cpp $$ROOT/src/VoiceRecorder.cpp
HEADERS += $$ROOT/src/VoiceRecorder.h $$ROOT/src/GstGuard.h
