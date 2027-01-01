// Copyright (c) 2026 Rumen G.Bogdanovski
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

#ifndef __SCHEDULERUSAGEBAR_H
#define __SCHEDULERUSAGEBAR_H

#include <QColor>
#include <QMetaType>
#include <QRectF>
#include "widget_state.h"

class QPainter;

/* The use of the hours of a project: what is used in green, what is planned for tonight in orange and
   what is left in grey. The whole bar is red when nothing is left, the limit of the semester is reached. */
struct SchedulerUsage {
	bool allocated = false;
	qint64 total = 0;	// seconds
	qint64 used = 0;
	qint64 planned = 0;

	bool isExhausted() const { return allocated && used >= total; }
	/* the parts of the bar that are used and planned, 0 to 1, together at most 1 */
	double usedPart() const;
	double plannedPart() const;

	// the green and the orange of the runs in the altitude chart
	static QColor usedColor() { return STATE_OK_TEXT; }
	static QColor plannedColor() { return STATE_BUSY_TEXT; }
	static QColor leftColor() { return QColor(0x4a, 0x4a, 0x4a); }
	static QColor exhaustedColor() { return QColor(0xd9, 0x3c, 0x3c); }

	void paint(QPainter *painter, const QRectF& rect) const;
};

Q_DECLARE_METATYPE(SchedulerUsage)

#endif // __SCHEDULERUSAGEBAR_H
