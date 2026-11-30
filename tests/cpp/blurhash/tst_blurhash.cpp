// SPDX-License-Identifier: GPL-3.0-or-later
// src/Blurhash.h and BlurProvider.h: a sender's blurhash is drawn as the
// reference decoder draws it, and only a well-formed one; whatever comes,
// at most a kSide square is made. What Rustrx sends decodes as it was.
// Planted-bug: take nx from flag / 9 (x and y swapped): wavesRunTheRightWay
// fails; swap R and B in both: the red-only check there fails.
// Planted-bug: drop the length check against the components:
// refusesMalformed fails. Planted-bug: drop the colour range check, or the
// first character's 80 at most (a tenth row read past the table):
// refusesMalformed fails. Planted-bug: encode the AC with the sign lost
// (qAbs before signPow): solidAndGradientEncode fails. Planted-bug: put
// the hash into the URL as it is: urlSurvivesUrlCharacters fails.
#include <QElapsedTimer>
#include <QtTest>
#include "BlurProvider.h"
#include "Blurhash.h"

class TestBlurhash : public QObject
{
    Q_OBJECT

    static QByteArray d(int v, int n) { return Blurhash::digits(v, n); }

private slots:
    // the sample of blurha.sh: 4 x 3 components, 28 characters, its
    // average colour the DC's ("HV6n" is 0x979695)
    void publishedSample()
    {
        const QByteArray h("LEHV6nWB2yk8pyo0adR*.7kCMdnj");
        QVERIFY(Blurhash::valid(h));
        QCOMPARE(Blurhash::number(h, 2, 4), 0x979695);
        const QImage img = Blurhash::decode(h);
        QCOMPARE(img.size(), QSize(Blurhash::kSide, Blurhash::kSide));
        double r = 0, g = 0, b = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) {
                const QRgb p = img.pixel(x, y);
                r += Blurhash::toLinear(qRed(p));
                g += Blurhash::toLinear(qGreen(p));
                b += Blurhash::toLinear(qBlue(p));
            }
        const int n = img.width() * img.height();
        QVERIFY(qAbs(Blurhash::toSrgb(r / n) - 0x97) <= 6);
        QVERIFY(qAbs(Blurhash::toSrgb(g / n) - 0x96) <= 6);
        QVERIFY(qAbs(Blurhash::toSrgb(b / n) - 0x95) <= 6);
    }

    // one component: a solid colour, every pixel exactly it (by hand:
    // 0x123456 is 2, 7, 15, 4 in base 83)
    void oneComponentIsSolid()
    {
        for (int v = 0; v < 256; ++v)
            QCOMPARE(Blurhash::toSrgb(Blurhash::toLinear(v)), v);
        // in float it rounds as the reference does in double
        int off = 0;
        for (int i = -1000; i <= 101000; ++i) {
            const double x = qBound(0.0, i / 100000.0, 1.0);
            const int ref = x <= 0.0031308 ? int(x * 12.92 * 255 + 0.5) : int((1.055 * qPow(x, 1 / 2.4) - 0.055) * 255 + 0.5);
            off += Blurhash::toSrgb(float(i / 100000.0)) != ref;
        }
        QVERIFY2(off <= 2, qPrintable(QString::number(off)));
        const QImage img = Blurhash::decode("0027F4");
        QVERIFY(!img.isNull());
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x)
                QCOMPARE(img.pixel(x, y), qRgb(0x12, 0x34, 0x56));
    }

    // 2 x 1 varies across, 1 x 2 down, never the other way (the first
    // character is (nx - 1) + 9 (ny - 1))
    void wavesRunTheRightWay()
    {
        // the largest AC (18, 18, 18 = 6858: "~q"), max 1 ("~")
        const QByteArray across = "1~" + d(0x808080, 4) + "~q";
        const QByteArray down = "9~" + d(0x808080, 4) + "~q";
        const QImage a = Blurhash::decode(across), b = Blurhash::decode(down);
        QVERIFY(!a.isNull() && !b.isNull());
        const int last = Blurhash::kSide - 1;
        QVERIFY(qRed(a.pixel(0, 0)) > qRed(a.pixel(last, 0)) + 100);
        QCOMPARE(a.pixel(0, 0), a.pixel(0, last));
        QVERIFY(qRed(b.pixel(0, 0)) > qRed(b.pixel(0, last)) + 100);
        QCOMPARE(b.pixel(0, 0), b.pixel(last, 0));
        // only red's wave (18, 9, 9 = 6669: "~M"): green and blue stay flat
        const QImage red = Blurhash::decode("1~" + d(0x808080, 4) + d(18 * 361 + 9 * 19 + 9, 2));
        QVERIFY(qRed(red.pixel(0, 0)) > qRed(red.pixel(last, 0)) + 100);
        QCOMPARE(qGreen(red.pixel(0, 0)), qGreen(red.pixel(last, 0)));
        QCOMPARE(qBlue(red.pixel(0, 0)), qBlue(red.pixel(last, 0)));
        // and the encoder puts a red-only gradient into red
        QImage gradient(32, 8, QImage::Format_RGB32);
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 32; ++x)
                gradient.setPixel(x, y, qRgb(255 - 8 * x, 128, 128));
        const QByteArray e = Blurhash::encode(gradient, 2, 1);
        const int ac = Blurhash::number(e, 6, 2);
        // (green and blue flat, only near 9: the odd wave's sum over pixel
        // corners, as for a solid picture)
        QVERIFY(ac / 361 >= 15);
        QCOMPARE(ac / 19 % 19, ac % 19);
        QVERIFY(qAbs(ac % 19 - 9) <= 2);
    }

    void refusesMalformed()
    {
        const QByteArray good("LEHV6nWB2yk8pyo0adR*.7kCMdnj");
        QVERIFY(!Blurhash::valid(good.left(27)));
        QVERIFY(!Blurhash::valid(good + "00"));
        QVERIFY(!Blurhash::valid(QByteArray("LEHV6nWB2yk8pyo0adR*.7kCMdn/")));
        QVERIFY(!Blurhash::valid(QByteArray("LEHV6nWB2yk8pyo0adR*.7kCMdn\xe9")));
        QVERIFY(!Blurhash::valid(QByteArray("LEHV6nWB2yk8pyo0adR*.7kCMdn\0", 28)));
        QVERIFY(!Blurhash::valid(QByteArray()));
        QVERIFY(!Blurhash::valid("0000"));
        // a colour past 0xffffff, an AC past 18, 18, 18
        QVERIFY(!Blurhash::valid("00" + d(0x1000000, 4)));
        QVERIFY(!Blurhash::valid("1~" + d(0x808080, 4) + d(19 * 19 * 19, 2)));
        // every character the last one: 166 long as 9 x 9 says, but its colour is out of range
        QVERIFY(!Blurhash::valid(QByteArray(166, '~')));
        QVERIFY(Blurhash::decode(QByteArray(166, '~')).isNull());
        QVERIFY(Blurhash::decode(QByteArray(10 * 1024, '0')).isNull());
        QVERIFY(Blurhash::decode(good.left(27)).isNull());
        // 9 x 9 is '|' (80); '}' and '~' would say 10 down, and a table has 9
        QVERIFY(Blurhash::valid("|~" + d(0, 4) + QByteArray(160, '0')));
        QVERIFY(!Blurhash::valid("|~" + d(0, 4) + QByteArray(160, '0') + "00"));
        // (1 x 10 is 24 long, 2 x 10 is 44)
        QVERIFY(!Blurhash::valid("}~" + d(0, 4) + QByteArray(18, '0')));
        QVERIFY(!Blurhash::valid("~~" + d(0, 4) + QByteArray(38, '0')));
        QVERIFY(Blurhash::decode("~~" + d(0, 4) + QByteArray(38, '0')).isNull());
    }

    // random bytes, random base 83 and first characters that lie: never a
    // crash, a null image or exactly kSide square
    void fuzzStaysBounded()
    {
        quint32 seed = 0x2448;
        auto next = [&seed]() { seed = seed * 1103515245u + 12345u; return seed >> 8; };
        int drawn = 0;
        for (int round = 0; round < 20000; ++round) {
            const int len = int(next() % 401);
            QByteArray h(len, '0');
            const bool any = round % 2;
            for (int i = 0; i < len; ++i)
                h[i] = any ? char(next() & 0xff) : Blurhash::alphabet()[next() % 83];
            if (round % 3 == 0 && len >= 6) {
                // a length that fits some flag, with that flag or another
                const int flag = int(next() % 83);
                h = h.left(4 + 2 * (flag % 9 + 1) * (flag / 9 + 1));
                h[0] = Blurhash::alphabet()[round % 6 == 0 ? flag : int(next() % 83)];
            }
            const QImage img = Blurhash::decode(h);
            QVERIFY(img.isNull() || img.size() == QSize(Blurhash::kSide, Blurhash::kSide));
            QCOMPARE(!img.isNull(), Blurhash::valid(h));
            drawn += !img.isNull();
            QCOMPARE(Blurhash::url(QString::fromLatin1(h)).isEmpty(), !Blurhash::valid(h));
        }
        QVERIFY(drawn > 100);
    }

    // a solid picture: 1 x 1 by hand, 4 x 3 drawn as the colour; a gradient
    // comes back as one
    void solidAndGradientEncode()
    {
        QImage solid(40, 30, QImage::Format_RGB32);
        solid.fill(qRgb(0x12, 0x34, 0x56));
        QCOMPARE(Blurhash::encode(solid, 1, 1), QByteArray("0027F4"));
        // 4 x 3 ("L"): the DC exact; the odd waves are not quite zero over
        // pixel corners (the reference samples at x, not x + 0.5), but
        // drawn it is the colour still
        const QByteArray four = Blurhash::encodeFor(solid);
        QCOMPARE(four.left(6), QByteArray("L%27F4").replace('%', four.at(1)));
        const QImage again = Blurhash::decode(four);
        int worst = 0;
        for (int y = 0; y < again.height(); ++y)
            for (int x = 0; x < again.width(); ++x) {
                const QRgb p = again.pixel(x, y);
                worst = qMax(worst, qMax(qAbs(qRed(p) - 0x12), qMax(qAbs(qGreen(p) - 0x34), qAbs(qBlue(p) - 0x56))));
            }
        qInfo("a solid picture's 4 x 3 blur is off by %d at most", worst);
        QVERIFY(worst <= 12);
        QImage tall(30, 40, QImage::Format_RGB32);
        tall.fill(qRgb(0x12, 0x34, 0x56));
        QCOMPARE(Blurhash::encodeFor(tall).at(0), Blurhash::alphabet()[2 + 3 * 9]);

        QImage grad(320, 240, QImage::Format_RGB32);
        for (int y = 0; y < grad.height(); ++y)
            for (int x = 0; x < grad.width(); ++x)
                grad.setPixel(x, y, qRgb(x * 255 / 319, 40, y * 255 / 239));
        const QByteArray h = Blurhash::encodeFor(grad);
        QVERIFY(Blurhash::valid(h));
        QCOMPARE(h.size(), 28);
        const QImage back = Blurhash::decode(h);
        const int last = Blurhash::kSide - 1;
        // red grows to the right, blue downwards, as in the picture
        QVERIFY(qRed(back.pixel(last, 16)) > qRed(back.pixel(0, 16)) + 120);
        QVERIFY(qBlue(back.pixel(16, last)) > qBlue(back.pixel(16, 0)) + 120);
        QVERIFY(qAbs(qRed(back.pixel(last, 16)) - qBlue(back.pixel(16, last))) < 40);
        QVERIFY(Blurhash::encode(QImage(), 4, 3).isEmpty());
        QVERIFY(Blurhash::encode(solid, 0, 3).isEmpty());
        QVERIFY(Blurhash::encode(solid, 4, 10).isEmpty());
    }

    // base 83 has # ? % and more: the address is hex, and back
    void urlSurvivesUrlCharacters()
    {
        const QByteArray h = "1%" + d(0x808080, 4) + "#?";
        QVERIFY(Blurhash::valid(h));
        const QString url = Blurhash::url(QString::fromLatin1(h));
        QVERIFY(url.startsWith(QLatin1String("image://rxblur/")));
        const QString id = url.mid(15);
        QVERIFY(!id.contains(QLatin1Char('#')) && !id.contains(QLatin1Char('?')) && !id.contains(QLatin1Char('%')));
        QCOMPARE(Blurhash::fromId(id), h);
        QCOMPARE(QUrl(url).path().mid(1), id);
        QVERIFY(Blurhash::fromId(QStringLiteral("abc")).isEmpty());
        QVERIFY(Blurhash::fromId(QStringLiteral("zz")).isEmpty());
        QVERIFY(Blurhash::fromId(QString(400, QLatin1Char('0'))).isEmpty());
        // past Latin-1 (toLatin1 makes it '?', which is base 83)
        QString wide = QString::fromLatin1("0027F4");
        wide[5] = QChar(0x20ac);
        QVERIFY(Blurhash::url(wide).isEmpty());
        QVERIFY(Blurhash::url(QString()).isEmpty());
    }

    // the provider draws kSide whatever size is asked, nothing for a bad id
    void providerKeepsItsSize()
    {
        BlurProvider p;
        QSize size;
        const QString id = Blurhash::url(QStringLiteral("LEHV6nWB2yk8pyo0adR*.7kCMdnj")).mid(15);
        const QImage img = p.requestImage(id, &size, QSize(4000, 4000));
        QCOMPARE(img.size(), QSize(Blurhash::kSide, Blurhash::kSide));
        QCOMPARE(size, img.size());
        QVERIFY(p.requestImage(QStringLiteral("../../etc/passwd"), &size, QSize()).isNull());
    }

    // the time it takes, on this host (the phone's is in the perf: blurhash line)
    void timing()
    {
        const QByteArray worst = "|~" + d(0x808080, 4) + QByteArray(160, '9');
        const QByteArray usual("LEHV6nWB2yk8pyo0adR*.7kCMdnj");
        QVERIFY(Blurhash::valid(worst));
        const int runs = 2000;
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < runs; ++i)
            Blurhash::decode(worst);
        const double worstUs = t.nsecsElapsed() / 1000.0 / runs;
        t.restart();
        for (int i = 0; i < runs; ++i)
            Blurhash::decode(usual);
        const double usualUs = t.nsecsElapsed() / 1000.0 / runs;
        QImage thumb(800, 600, QImage::Format_RGB32);
        thumb.fill(qRgb(10, 200, 30));
        t.restart();
        for (int i = 0; i < 50; ++i)
            Blurhash::encodeFor(thumb);
        const double encodeUs = t.nsecsElapsed() / 1000.0 / 50;
        qInfo("decode 9x9 %.1f us, 4x3 %.1f us; encode from an 800x600 thumbnail %.1f us", worstUs, usualUs, encodeUs);
    }
};

QTEST_GUILESS_MAIN(TestBlurhash)
#include "tst_blurhash.moc"
