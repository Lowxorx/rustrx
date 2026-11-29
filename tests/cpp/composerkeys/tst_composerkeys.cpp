// SPDX-License-Identifier: GPL-3.0-or-later
// ComposerKeys (src/ComposerKeys.h): which hardware key sends, and Up in an
// empty composer, both as the decision alone and through the event filter
// on a stand-in for the TextEdit (a key the filter takes never reaches it).
//
// Each test names the bug it exists to catch ("Planted-bug:").

#include "ComposerKeys.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QtTest>

namespace {

// stands in for Silica's inner TextEdit: counts the keys that reach it
class Field : public QObject
{
public:
    int keys = 0;
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::KeyPress) {
            ++keys;
            return true;
        }
        return QObject::event(e);
    }
};

bool press(QObject *to, int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QKeyEvent e(QEvent::KeyPress, key, mods);
    return QCoreApplication::sendEvent(to, &e);
}

}

class TestComposerKeys : public QObject
{
    Q_OBJECT

private slots:
    // off (the default) changes nothing: Enter, Shift+Enter and Ctrl+Enter
    // all stay the field's. Planted-bug: treat "" as "enter".
    void offLeavesEveryKeyToTheField()
    {
        for (bool slide : { false, true }) {
            QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::NoModifier, "", slide, false), ComposerKeys::None);
            QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::ShiftModifier, "", slide, false), ComposerKeys::None);
            QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::ControlModifier, "", slide, false), ComposerKeys::None);
        }
    }

    // "enter": Enter sends and Shift+Enter is a new line, only while the
    // slide-out keyboard is open; with it closed the on-screen keyboard's
    // Enter (a Return key in Jolla's keyboard) is never taken. The keypad's Enter counts.
    // Planted-bug: drop the slideOpen check (on-screen Enter would send).
    void enterSendsOnlyWithTheSlideOpen()
    {
        QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::NoModifier, "enter", true, false), ComposerKeys::Send);
        QCOMPARE(ComposerKeys::decide(Qt::Key_Enter, Qt::KeypadModifier, "enter", true, false), ComposerKeys::Send);
        QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::ShiftModifier, "enter", true, false), ComposerKeys::Newline);
        QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::NoModifier, "enter", false, false), ComposerKeys::None);
        QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::ShiftModifier, "enter", false, false), ComposerKeys::None);
    }

    // "ctrl": only Ctrl+Enter sends, slide open or not; plain Enter stays a
    // new line. Planted-bug: send on any Enter in "ctrl".
    void ctrlEnterSends()
    {
        for (bool slide : { false, true }) {
            QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::ControlModifier, "ctrl", slide, false), ComposerKeys::Send);
            QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::NoModifier, "ctrl", slide, false), ComposerKeys::None);
            QCOMPARE(ComposerKeys::decide(Qt::Key_Return, Qt::ShiftModifier, "ctrl", slide, false), ComposerKeys::None);
        }
    }

    // Up edits only when the page says so (an empty field, nothing replied
    // to or edited); Shift+Up (selecting) never. Planted-bug: ignore upEdits.
    void upEditsOnlyAnEmptyField()
    {
        QCOMPARE(ComposerKeys::decide(Qt::Key_Up, Qt::NoModifier, "", false, true), ComposerKeys::EditLast);
        QCOMPARE(ComposerKeys::decide(Qt::Key_Up, Qt::NoModifier, "", false, false), ComposerKeys::None);
        QCOMPARE(ComposerKeys::decide(Qt::Key_Up, Qt::ShiftModifier, "", false, true), ComposerKeys::None);
        QCOMPARE(ComposerKeys::decide(Qt::Key_Down, Qt::NoModifier, "", false, true), ComposerKeys::None);
    }

    // through the filter: a key it acts on is taken (the field never sees
    // it) and told once; any other key reaches the field. Planted-bug:
    // return false after emitting (the field would add the line break too).
    void theFilterTakesWhatItActsOn()
    {
        Field field;
        ComposerKeys keys;
        keys.setTarget(&field);
        keys.setProperty("sendKey", QStringLiteral("enter"));
        keys.setProperty("slideOpen", true);
        QSignalSpy sent(&keys, &ComposerKeys::sendPressed);
        QSignalSpy newline(&keys, &ComposerKeys::newlinePressed);
        QSignalSpy up(&keys, &ComposerKeys::editLastPressed);

        press(&field, Qt::Key_Return);
        QCOMPARE(sent.count(), 1);
        QCOMPARE(field.keys, 0);
        press(&field, Qt::Key_Return, Qt::ShiftModifier);
        QCOMPARE(newline.count(), 1);
        QCOMPARE(field.keys, 0);
        press(&field, Qt::Key_A);
        QCOMPARE(field.keys, 1);
        press(&field, Qt::Key_Up);
        QCOMPARE(up.count(), 0);
        QCOMPARE(field.keys, 2);
        keys.setProperty("upEdits", true);
        press(&field, Qt::Key_Up);
        QCOMPARE(up.count(), 1);
        QCOMPARE(field.keys, 2);

        // the slide closed: Enter is the field's again
        keys.setProperty("slideOpen", false);
        press(&field, Qt::Key_Return);
        QCOMPARE(sent.count(), 1);
        QCOMPARE(field.keys, 3);

        // another target: the old one is let go
        Field other;
        keys.setTarget(&other);
        keys.setProperty("slideOpen", true);
        press(&field, Qt::Key_Return);
        QCOMPARE(sent.count(), 1);
        QCOMPARE(field.keys, 4);
        press(&other, Qt::Key_Return);
        QCOMPARE(sent.count(), 2);
    }
};

QTEST_GUILESS_MAIN(TestComposerKeys)
#include "tst_composerkeys.moc"
