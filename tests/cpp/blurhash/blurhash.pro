# SPDX-License-Identifier: GPL-3.0-or-later
include(../common.pri)
QT += quick
TARGET = tst_blurhash
SOURCES += tst_blurhash.cpp
HEADERS += $$ROOT/src/Blurhash.h $$ROOT/src/BlurProvider.h
