/**
 * @file test_automation_icons.cpp
 * @brief AutomationIcons: every glyph draws, in the application palette's tones, as SWMMVis's own
 * icons do, and follows a palette change without a refresh.
 * @details Renders at 48 px, where a 1.5 stroke is 3 px wide, so a stroke's middle row holds the
 * exact tone. Saves each glyph in the Normal, Disabled and Selected modes to glyphs.png beneath
 * the verification directory for review.
 * @author Caleb Buahin <caleb.buahin@gmail.com>
 * @date 2026
 * @copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
 * @license GPL-3.0-or-later
 */
#include "AutomationIcons.hpp"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QtTest>

using namespace SwmmvisAutomation;

namespace
{
const QList<QPair<AutomationIcon, QString>> kGlyphs{
    {AutomationIcon::CheckPython, "check-python"},
    {AutomationIcon::OpenScript, "open-script"},
    {AutomationIcon::NewTool, "new-tool"},
    {AutomationIcon::NewCoupling, "new-coupling"},
    {AutomationIcon::Workspace, "workspace"},
    {AutomationIcon::Console, "console"},
    {AutomationIcon::Toolbox, "toolbox"},
    {AutomationIcon::ScriptDocument, "script-document"}};

/** @brief The number of fully opaque pixels of exactly @p color in @p icon drawn at 48 px. */
int pixelsOf(const QIcon &icon, const QColor &color, QIcon::Mode mode = QIcon::Normal)
{
    const QImage image =
        icon.pixmap(QSize(48, 48), 1.0, mode).toImage().convertToFormat(QImage::Format_ARGB32);
    int count = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            count += image.pixel(x, y) == color.rgba();
    return count;
}

/** @brief SWMMVis's disabled tone: @p fg 42 %, @p bg 58 %, channels truncated. */
QColor disabledTone(const QColor &fg, const QColor &bg)
{
    return QColor(int(fg.red() * 0.42 + bg.red() * 0.58),
                  int(fg.green() * 0.42 + bg.green() * 0.58),
                  int(fg.blue() * 0.42 + bg.blue() * 0.58));
}

void usePalette(const QColor &text, const QColor &accent)
{
    QPalette palette = QApplication::palette();
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::Accent, accent);
    palette.setColor(QPalette::Window, QColor("#f4f6f9"));
    palette.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    QApplication::setPalette(palette);
}
} // namespace

/** @brief The plugin's icons, without the application. */
class TestAutomationIcons final : public QObject
{
    Q_OBJECT
    const QString mDirectory = QStringLiteral(SWMMVIS_TEST_VERIFICATION_DIRECTORY);

private slots:
    void initTestCase() { QVERIFY(QDir().mkpath(mDirectory)); }

    /** @brief Every glyph draws; the sheet of all three modes is saved for review. */
    void everyGlyphDraws()
    {
        usePalette(QColor("#1c2430"), QColor("#1e5096"));
        const QList<QIcon::Mode> modes{QIcon::Normal, QIcon::Disabled, QIcon::Selected};
        QImage sheet(48 * int(kGlyphs.size()), 48 * int(modes.size()), QImage::Format_ARGB32);
        sheet.fill(QColor("#f4f6f9"));
        QPainter painter(&sheet);
        for (int row = 0; row < modes.size(); ++row) {
            if (modes[row] == QIcon::Selected)
                painter.fillRect(0, 48 * row, sheet.width(), 48, QColor("#1e5096"));
            for (int column = 0; column < kGlyphs.size(); ++column) {
                const auto icon = automationIcon(kGlyphs[column].first);
                QVERIFY2(!icon.isNull(), qPrintable(kGlyphs[column].second));
                const auto pixmap = icon.pixmap(QSize(48, 48), 1.0, modes[row]);
                QVERIFY2(!pixmap.isNull(), qPrintable(kGlyphs[column].second));
                painter.drawPixmap(48 * column, 48 * row, pixmap);
            }
        }
        painter.end();
        QVERIFY(sheet.save(QDir(mDirectory).filePath("glyphs.png")));
    }

    /** @brief The body is drawn in ButtonText and the meaningful part in Accent; after a palette
     * change the same icon draws the new tones. */
    void tonesFollowThePalette()
    {
        const QColor text("#102030"), accent("#c04000");
        usePalette(text, accent);
        const auto icon = automationIcon(AutomationIcon::NewTool);
        QVERIFY(pixelsOf(icon, text) > 0);
        QVERIFY(pixelsOf(icon, accent) > 0);

        const QColor otherText("#305010"), otherAccent("#0050c0");
        usePalette(otherText, otherAccent);
        QVERIFY(pixelsOf(icon, otherText) > 0);
        QVERIFY(pixelsOf(icon, otherAccent) > 0);
        QCOMPARE(pixelsOf(icon, text), 0);
        QCOMPARE(pixelsOf(icon, accent), 0);
    }

    /** @brief Disabled mixes both tones 42 % toward Window; Selected draws HighlightedText only. */
    void disabledAndSelectedModes()
    {
        const QColor text("#102030"), accent("#c04000");
        usePalette(text, accent);
        const QColor window = QApplication::palette().color(QPalette::Window);
        const auto icon = automationIcon(AutomationIcon::NewTool);
        QVERIFY(pixelsOf(icon, disabledTone(text, window), QIcon::Disabled) > 0);
        QVERIFY(pixelsOf(icon, disabledTone(accent, window), QIcon::Disabled) > 0);
        QCOMPARE(pixelsOf(icon, text, QIcon::Disabled), 0);
        QVERIFY(pixelsOf(icon, QColor("#ffffff"), QIcon::Selected) > 0);
        QCOMPARE(pixelsOf(icon, accent, QIcon::Selected), 0);
    }
};

QTEST_MAIN(TestAutomationIcons)
#include "test_automation_icons.moc"
