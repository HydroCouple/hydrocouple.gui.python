/**
 * @file AutomationIcons.cpp
 * @brief The plugin's icons; see AutomationIcons.hpp.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "AutomationIcons.hpp"

#include <QFile>
#include <QGuiApplication>
#include <QIconEngine>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPixmapCache>
#include <QSvgRenderer>

namespace SwmmvisAutomation
{
namespace
{

/** @brief The share of the tone in a disabled glyph, the rest being Window, as in SWMMVis. */
constexpr qreal kDisabledShare = 0.42;

/** @brief @p fg weighted @p fgShare over @p bg, opaque, channels truncated as SWMMVis does. */
QColor mixed(const QColor &fg, const QColor &bg, qreal fgShare)
{
    const qreal bgShare = 1.0 - fgShare;
    return QColor(int(fg.red() * fgShare + bg.red() * bgShare),
                  int(fg.green() * fgShare + bg.green() * bgShare),
                  int(fg.blue() * fgShare + bg.blue() * bgShare));
}

/** @brief Draws one resource SVG with #777777 and #0071BF replaced by the palette's tones. */
class AutomationIconEngine final : public QIconEngine
{
public:
    explicit AutomationIconEngine(const QString &path) : mPath(path) {}

    QIconEngine *clone() const override { return new AutomationIconEngine(mPath); }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        const QPixmap pixmap = scaledPixmap(rect.size(), mode, state, dpr);
        if (!pixmap.isNull())
            painter->drawPixmap(rect, pixmap);
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state,
                         qreal scale) override
    {
        if (size.isEmpty() || source().isEmpty())
            return {};
        const QPalette palette = QGuiApplication::palette();
        // The palette's key changes with every theme or contrast switch, so no pixmap goes stale.
        const QString key = QStringLiteral("swmmvis-automation-icon|%1|%2|%3|%4|%5x%6|%7")
                                .arg(mPath)
                                .arg(palette.cacheKey())
                                .arg(int(mode))
                                .arg(int(state))
                                .arg(size.width())
                                .arg(size.height())
                                .arg(scale);
        QPixmap pixmap;
        if (QPixmapCache::find(key, &pixmap))
            return pixmap;
        QColor glyph = palette.color(QPalette::Active, QPalette::ButtonText);
        QColor accent = palette.color(QPalette::Active, QPalette::Accent);
        if (mode == QIcon::Disabled) {
            const QColor window = palette.color(QPalette::Active, QPalette::Window);
            glyph = mixed(glyph, window, kDisabledShare);
            accent = mixed(accent, window, kDisabledShare);
        } else if (mode == QIcon::Selected) {
            glyph = accent = palette.color(QPalette::Active, QPalette::HighlightedText);
        }
        QByteArray svg = source();
        svg.replace("#777777", glyph.name(QColor::HexRgb).toLatin1());
        svg.replace("#0071BF", accent.name(QColor::HexRgb).toLatin1());
        QSvgRenderer renderer(svg);
        if (!renderer.isValid())
            return {};
        QImage image(size * scale, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(size * scale)));
        painter.end();
        image.setDevicePixelRatio(scale);
        pixmap = QPixmap::fromImage(image);
        QPixmapCache::insert(key, pixmap);
        return pixmap;
    }

    bool isNull() override { return source().isEmpty(); }

private:
    /** @brief The resource's bytes, read once. */
    const QByteArray &source()
    {
        if (!mLoaded) {
            mLoaded = true;
            QFile file(mPath);
            if (file.open(QIODevice::ReadOnly))
                mSvg = file.readAll();
        }
        return mSvg;
    }

    QString mPath;
    QByteArray mSvg;
    bool mLoaded = false;
};

QString resourceName(AutomationIcon kind)
{
    switch (kind) {
    case AutomationIcon::CheckPython:
        return QStringLiteral("check-python");
    case AutomationIcon::OpenScript:
        return QStringLiteral("open-script");
    case AutomationIcon::NewTool:
        return QStringLiteral("new-tool");
    case AutomationIcon::NewCoupling:
        return QStringLiteral("new-coupling");
    case AutomationIcon::Workspace:
        return QStringLiteral("workspace");
    case AutomationIcon::Console:
        return QStringLiteral("console");
    case AutomationIcon::Toolbox:
        return QStringLiteral("toolbox");
    case AutomationIcon::ScriptDocument:
        return QStringLiteral("script-document");
    }
    return {};
}

} // namespace

QIcon automationIcon(AutomationIcon kind)
{
    const auto path = QStringLiteral(":/swmmvis/automation/icons/%1.svg").arg(resourceName(kind));
    if (!QFile::exists(path))
        return {};
    return QIcon(new AutomationIconEngine(path));
}

} // namespace SwmmvisAutomation
