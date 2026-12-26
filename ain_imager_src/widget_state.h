// Copyright (c) 2020 Rumen G.Bogdanovski
// All rights reserved.
//
// You can use this software under the terms of 'INDIGO Astronomy
// open-source license' (see LICENSE.md).
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHORS 'AS IS' AND ANY EXPRESS
// OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
// GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
// WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
// NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
// SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#ifndef _WIDGET_STATE_H
#define _WIDGET_STATE_H

#include <QColor>
#include <QString>

/* The colors of Ain, defined once: every widget, list and text showing a state takes them from here. */

// the background of a widget of a property in its state, enabled and disabled
static const QColor STATE_IDLE_BACKGROUND(0x27, 0x27, 0x27);
static const QColor STATE_OK_BACKGROUND(0x27, 0x37, 0x27);
static const QColor STATE_OK_DISABLED_SPIN_BACKGROUND(0x22, 0x22, 0x22);
static const QColor STATE_BUSY_BACKGROUND(0x34, 0x34, 0x22);
static const QColor STATE_BUSY_DISABLED_BACKGROUND(0x32, 0x32, 0x22);
static const QColor STATE_ALERT_BACKGROUND(0x34, 0x24, 0x24);
static const QColor STATE_ALERT_DISABLED_BACKGROUND(0x32, 0x24, 0x24);
static const QColor DISABLED_TEXT(0x70, 0x70, 0x70);

// the text of the log in the state of the message, and of a warning
static const QColor LOG_BUSY_TEXT(0xff, 0xa5, 0x00);
static const QColor LOG_ALERT_TEXT(0xe0, 0x00, 0x00);

// the text of a state in the lists of the scheduler, its altitude chart and its bars: the orange and
// the red of led-orange.png and led-red.png, the green in the hue of led-green.png a little less saturated
static const QColor STATE_OK_TEXT(0x59, 0xe6, 0x39);
static const QColor STATE_BUSY_TEXT(241, 183, 1);
static const QColor STATE_ALERT_TEXT(241, 1, 1);

// the present time in the altitude chart and in the bars of the plan cards of the scheduler, red
static const QColor NOW_LINE(0xf0, 0x30, 0x30);

// the dots of where an image is saved or downloaded
#define INDICATOR_GREEN                "#3b9640"
#define INDICATOR_BLUE                 "#3b96ff"

// the palette of the highlighted text of a task, it suits the dark style sheet
static const QColor SYNTAX_COMMENT(0x80, 0x80, 0x80);
static const QColor SYNTAX_KEY(0xe0, 0xa0, 0x60);
static const QColor SYNTAX_VALUE(0xe0, 0xd0, 0xa0);
static const QColor SYNTAX_STRING(0x90, 0xd0, 0x90);
static const QColor SYNTAX_NUMBER(0xd0, 0xa0, 0xe0);
static const QColor SYNTAX_KEYWORD(0x80, 0xb0, 0xf0);
static const QColor SYNTAX_CLASS(0x60, 0xd0, 0xc0);
static const QColor SYNTAX_FUNCTION(0xe0, 0xe0, 0xa0);
static const QColor SYNTAX_VARIABLE(0xa0, 0xd0, 0xf0);

#define set_alert(widget) (widget->setStyleSheet(QString("*:enabled { background-color: %1;} *:!enabled { background-color: %2;}").arg(STATE_ALERT_BACKGROUND.name(), STATE_ALERT_DISABLED_BACKGROUND.name())))
#define set_idle(widget) (widget->setStyleSheet(QString("*:enabled {background-color: %1;} *:!enabled {background-color: %1;}").arg(STATE_IDLE_BACKGROUND.name())))
#define set_busy(widget) (widget->setStyleSheet(QString("*:enabled {background-color: %1;} *:!enabled {background-color: %2;}").arg(STATE_BUSY_BACKGROUND.name(), STATE_BUSY_DISABLED_BACKGROUND.name())))
#define set_ok(widget) (widget->setStyleSheet(QString("*:enabled {background-color: %1;} QSpinBox:!enabled {background-color: %2;}").arg(STATE_IDLE_BACKGROUND.name(), STATE_OK_DISABLED_SPIN_BACKGROUND.name())))
#define set_ok2(widget) (widget->setStyleSheet(QString("background-color: %1;").arg(STATE_OK_BACKGROUND.name())))
#define set_disabled(widget) (widget->setStyleSheet(QString("background-color: %1; color: %2;").arg(STATE_IDLE_BACKGROUND.name(), DISABLED_TEXT.name())))


#define SAVE_BOTH_INDICATOR            "<font color='" INDICATOR_GREEN "'><b>●</b></font>"
#define SAVE_REMOTE_INDICATOR          "<font color='" INDICATOR_BLUE "'><b>●</b></font>"
#define DOWNLOAD_INDICATOR             "<font color='" INDICATOR_GREEN "'><b>●</b></font>"

#define SAVE_LOCAL_INDICATOR           "<font color='" INDICATOR_GREEN "'><b>◉</b></font>"
#define PREVIEW_REMOTE_INDICATOR       "<font color='" INDICATOR_BLUE "'><b>◉</b></font>"
#define DOWNLOAD_REMOVE_INDICATOR      "<font color='" INDICATOR_GREEN "'><b>◉</b></font>"

#endif /* _WIDGET_STATE_H */
