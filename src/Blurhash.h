// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef RUSTRX_BLURHASH_H
#define RUSTRX_BLURHASH_H

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QtMath>

// A picture's or video's blurhash (blurha.sh, MSC2448: the event's
// xyz.amorgan.blurhash or blurhash): a few colour waves in base 83, drawn
// blurred where the thumbnail is still loading. It comes from the sender,
// so it is checked whole before anything is drawn: its length, every
// character and the length its first character announces; a colour out of
// range fails it too. What is drawn is always kSide x kSide, whatever the
// event says about the picture; the Image stretches it to the picture's box.
// encode makes one from a picture Rustrx sends (from its thumbnail, made
// small first).
namespace Blurhash {

static const int kSide = 32;
// 9 x 9 components: 4 + 2 * 81 characters
static const int kMaxLength = 166;
static const int kMinLength = 6;

inline const char *alphabet()
{
    return "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz#$%*+,-.:;=?@[]^_{|}~";
}

// the character values and sRGB to linear, made once (thread-safe: the
// provider decodes off the GUI thread while Media encodes on it)
struct Tables {
    int digit[256];
    float linear[256];
    Tables()
    {
        for (int i = 0; i < 256; ++i)
            digit[i] = -1;
        for (int i = 0; i < 83; ++i)
            digit[uchar(alphabet()[i])] = i;
        for (int i = 0; i < 256; ++i) {
            const double x = i / 255.0;
            linear[i] = float(x <= 0.04045 ? x / 12.92 : qPow((x + 0.055) / 1.055, 2.4));
        }
    }
};

inline const Tables &tables()
{
    static const Tables t;
    return t;
}

// a character's value, -1 for one outside the alphabet
inline int digit(char c)
{
    return tables().digit[uchar(c)];
}

inline int number(const QByteArray &h, int from, int count)
{
    int v = 0;
    for (int i = from; i < from + count; ++i)
        v = v * 83 + digit(h.at(i));
    return v;
}

inline bool valid(const QByteArray &h)
{
    if (h.size() < kMinLength || h.size() > kMaxLength)
        return false;
    for (char c : h)
        if (digit(c) < 0)
            return false;
    // 9 x 9 at most: the last two characters would say 10 down
    const int flag = digit(h.at(0));
    if (flag > 80)
        return false;
    const int nx = flag % 9 + 1, ny = flag / 9 + 1;
    if (h.size() != 4 + 2 * nx * ny)
        return false;
    if (number(h, 2, 4) > 0xffffff)
        return false;
    for (int i = 6; i < h.size(); i += 2)
        if (number(h, i, 2) >= 19 * 19 * 19)
            return false;
    return true;
}

inline float toLinear(int v)
{
    return tables().linear[qBound(0, v, 255)];
}

inline int toSrgb(float v)
{
    const float x = qBound(0.0f, v, 1.0f);
    if (x <= 0.0031308f)
        return int(x * 12.92f * 255 + 0.5f);
    return int((1.055f * float(qPow(x, 1 / 2.4)) - 0.055f) * 255 + 0.5f);
}

inline float signPow(float v, float e)
{
    return v < 0 ? -float(qPow(-v, e)) : float(qPow(v, e));
}

// the blur, kSide x kSide; a null image for a hash that fails valid()
inline QImage decode(const QByteArray &h)
{
    if (!valid(h))
        return QImage();
    const int flag = digit(h.at(0));
    const int nx = flag % 9 + 1, ny = flag / 9 + 1;
    const float maxAc = (digit(h.at(1)) + 1) / 166.0f;
    float colours[81][3];
    const int dc = number(h, 2, 4);
    colours[0][0] = toLinear(dc >> 16);
    colours[0][1] = toLinear((dc >> 8) & 255);
    colours[0][2] = toLinear(dc & 255);
    for (int i = 1; i < nx * ny; ++i) {
        const int v = number(h, 4 + 2 * i, 2);
        colours[i][0] = signPow((v / (19 * 19) - 9) / 9.0f, 2) * maxAc;
        colours[i][1] = signPow((v / 19 % 19 - 9) / 9.0f, 2) * maxAc;
        colours[i][2] = signPow((v % 19 - 9) / 9.0f, 2) * maxAc;
    }
    // the waves once per axis, not once per pixel
    float cx[9][kSide], cy[9][kSide];
    for (int i = 0; i < 9; ++i)
        for (int p = 0; p < kSide; ++p) {
            cx[i][p] = float(qCos(M_PI * p * i / kSide));
            cy[i][p] = cx[i][p];
        }
    QImage out(kSide, kSide, QImage::Format_RGB32);
    for (int y = 0; y < kSide; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < kSide; ++x) {
            float r = 0, g = 0, b = 0;
            for (int j = 0; j < ny; ++j)
                for (int i = 0; i < nx; ++i) {
                    const float basis = cx[i][x] * cy[j][y];
                    const float *c = colours[i + j * nx];
                    r += c[0] * basis;
                    g += c[1] * basis;
                    b += c[2] * basis;
                }
            line[x] = qRgb(toSrgb(r), toSrgb(g), toSrgb(b));
        }
    }
    return out;
}

inline QByteArray digits(int v, int count)
{
    QByteArray out(count, '0');
    for (int i = count - 1; i >= 0; --i) {
        out[i] = alphabet()[v % 83];
        v /= 83;
    }
    return out;
}

// a hash of nx x ny components (1..9 each) for a picture; empty for a null
// one. The picture is made kSide on its long side first, so this is cheap
// on the GUI thread.
inline QByteArray encode(const QImage &picture, int nx, int ny)
{
    if (picture.isNull() || nx < 1 || nx > 9 || ny < 1 || ny > 9)
        return QByteArray();
    const QImage small = picture.scaled(kSide, kSide, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                 .convertToFormat(QImage::Format_RGB32);
    const int w = small.width(), h = small.height();
    if (w < 1 || h < 1)
        return QByteArray();
    // in double, as the reference does: float sums of a solid picture left
    // its waves a little off zero, and the hash was no longer the solid one
    double cx[9][kSide], cy[9][kSide], lin[kSide][kSide][3];
    for (int i = 0; i < 9; ++i) {
        for (int x = 0; x < w; ++x)
            cx[i][x] = qCos(M_PI * i * x / w);
        for (int y = 0; y < h; ++y)
            cy[i][y] = qCos(M_PI * i * y / h);
    }
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(small.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            lin[y][x][0] = toLinear(qRed(line[x]));
            lin[y][x][1] = toLinear(qGreen(line[x]));
            lin[y][x][2] = toLinear(qBlue(line[x]));
        }
    }
    double factors[81][3];
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) {
            const double norm = (i == 0 && j == 0) ? 1.0 : 2.0;
            double r = 0, g = 0, b = 0;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const double basis = norm * cx[i][x] * cy[j][y];
                    r += basis * lin[y][x][0];
                    g += basis * lin[y][x][1];
                    b += basis * lin[y][x][2];
                }
            const double scale = 1.0 / (w * h);
            double *f = factors[i + j * nx];
            f[0] = r * scale;
            f[1] = g * scale;
            f[2] = b * scale;
        }
    const int count = nx * ny;
    QByteArray out = digits((nx - 1) + (ny - 1) * 9, 1);
    double maxValue = 1;
    if (count > 1) {
        double actual = 0;
        for (int k = 1; k < count; ++k)
            for (int c = 0; c < 3; ++c)
                actual = qMax(actual, qAbs(factors[k][c]));
        const int quantised = qBound(0, int(qFloor(actual * 166 - 0.5)), 82);
        maxValue = (quantised + 1) / 166.0;
        out += digits(quantised, 1);
    } else {
        out += digits(0, 1);
    }
    out += digits((toSrgb(float(factors[0][0])) << 16) + (toSrgb(float(factors[0][1])) << 8) + toSrgb(float(factors[0][2])), 4);
    for (int k = 1; k < count; ++k) {
        int q[3];
        for (int c = 0; c < 3; ++c)
            q[c] = qBound(0, int(qFloor(signPow(float(factors[k][c] / maxValue), 0.5f) * 9 + 9.5f)), 18);
        out += digits(q[0] * 19 * 19 + q[1] * 19 + q[2], 2);
    }
    return out;
}

// the components for a picture of this shape: 4 along its long side, 3
// across (as Element sends them)
inline QByteArray encodeFor(const QImage &picture)
{
    const bool tall = picture.height() > picture.width();
    return encode(picture, tall ? 3 : 4, tall ? 4 : 3);
}

// the provider's address for a hash, hex so none of base 83's characters
// (# ? % among them) means anything in a URL; empty for one that fails
inline QString url(const QString &hash)
{
    if (hash.size() > kMaxLength)
        return QString();
    const QByteArray h = hash.toLatin1();
    // toLatin1 makes anything past Latin-1 a '?', which is in the alphabet
    if (!valid(h) || QString::fromLatin1(h) != hash)
        return QString();
    return QStringLiteral("image://rxblur/") + QString::fromLatin1(h.toHex());
}

// the hash from the provider's id; empty for anything but even hex
inline QByteArray fromId(const QString &id)
{
    if (id.size() > 2 * kMaxLength || id.size() % 2)
        return QByteArray();
    for (QChar c : id)
        if (!((c >= QLatin1Char('0') && c <= QLatin1Char('9')) || (c >= QLatin1Char('a') && c <= QLatin1Char('f'))))
            return QByteArray();
    return QByteArray::fromHex(id.toLatin1());
}

}

#endif
