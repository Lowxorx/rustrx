// SPDX-License-Identifier: GPL-3.0-or-later
// A picture made into a custom emoji (src/EmojiPicture.h): the square in
// its middle, at most kEmojiEdge a side, and a file the core takes (fetch_emote
// keeps 256 KiB at most, else the emoji would never show).
//
// Each test names the bug it exists to catch ("Planted-bug:"); it was
// trusted only after failing against that bug planted on purpose.

#include "EmojiPicture.h"

#include <QtTest>

class TestEmojiPicture : public QObject
{
    Q_OBJECT
private slots:
    // Planted-bugs: scale without cutting (a squashed picture); cut from
    // the corner, not the middle; no scaling down.
    void theMiddleSquareAtMostTheEdge()
    {
        QImage wide(1000, 400, QImage::Format_RGB32);
        wide.fill(Qt::red);
        // the middle 400 x 400 green: only green is left
        for (int y = 0; y < 400; ++y)
            for (int x = 300; x < 700; ++x)
                wide.setPixel(x, y, qRgb(0, 255, 0));
        const QImage sq = EmojiPicture::square(wide);
        QCOMPARE(sq.size(), QSize(Keys::kEmojiEdge, Keys::kEmojiEdge));
        QCOMPARE(QColor(sq.pixel(2, 2)), QColor(Qt::green));
        QCOMPARE(QColor(sq.pixel(sq.width() - 3, sq.height() - 3)), QColor(Qt::green));
        // a small one stays its size
        QImage small(40, 64, QImage::Format_RGB32);
        small.fill(Qt::blue);
        QCOMPARE(EmojiPicture::square(small).size(), QSize(40, 40));
        QVERIFY(EmojiPicture::square(QImage()).isNull());
    }

    // PNG while it fits (it keeps transparency), else JPEG, else nothing.
    // Planted-bug: no size check (a PNG above the limit is sent).
    void aFileTheCoreTakes()
    {
        QImage flat(256, 256, QImage::Format_ARGB32);
        flat.fill(Qt::transparent);
        QString suffix;
        const QByteArray png = EmojiPicture::encode(flat, &suffix);
        QCOMPARE(suffix, QStringLiteral("png"));
        QVERIFY(png.startsWith("\x89PNG"));
        // noise does not pack: above a small limit as PNG, under it as JPEG
        QImage noise(256, 256, QImage::Format_RGB32);
        quint32 seed = 1;
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x) {
                seed = seed * 1664525u + 1013904223u;
                noise.setPixel(x, y, seed >> 8);
            }
        const QByteArray jpg = EmojiPicture::encode(noise, &suffix, 160 * 1024);
        QCOMPARE(suffix, QStringLiteral("jpg"));
        QVERIFY(!jpg.isEmpty() && jpg.size() <= 160 * 1024);
        QVERIFY(EmojiPicture::encode(noise, &suffix, 100).isEmpty());
    }

    // Only the crop dialog's square is removed once the flow is done, never
    // the picture it came from. Planted-bugs: no folder check (a gallery
    // picture named emoji-crop-* goes), no name check (any outgoing file).
    void onlyTheCropSquareIsRemoved()
    {
        const QString dir = QStringLiteral("/home/u/.cache/app/outgoing");
        QVERIFY(EmojiPicture::isCropFile(dir + "/emoji-crop-1796092618528.png", dir));
        QVERIFY(!EmojiPicture::isCropFile(QStringLiteral("/home/u/Pictures/emoji-crop-1.png"), dir));
        QVERIFY(!EmojiPicture::isCropFile(dir + "/sub/emoji-crop-1.png", dir));
        QVERIFY(!EmojiPicture::isCropFile(dir + "/emoji-1.png", dir));
        QVERIFY(!EmojiPicture::isCropFile(QString(), dir));
    }
};

QTEST_GUILESS_MAIN(TestEmojiPicture)
#include "tst_emojipicture.moc"
