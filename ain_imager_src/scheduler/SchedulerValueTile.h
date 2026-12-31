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

#ifndef __SCHEDULERVALUETILE_H
#define __SCHEDULERVALUETILE_H

#include <QFrame>

class QLabel;

/* A card with one value in large digits: its name and a note over it, and what it is before a change on its right.
   The labels are named after the tile: NameTitle, NameNote, NameValue and NameBefore. */
class SchedulerValueTile : public QFrame {
	Q_OBJECT
public:
	explicit SchedulerValueTile(const QString& name, QWidget *parent = nullptr);

	void setTitle(const QString& title, const QString& note = QString());
	/* before: the present value when the shown one is after a change, empty with no change */
	void setValue(const QString& value, const QString& before = QString());
	/* a change that can not be made: the present value in red, with what is wrong on its right */
	void setWrong(const QString& value, const QString& problem);
	/* the present value in grey, the change that can not be made would change it too */
	void setFaded(const QString& value);

private:
	void showValue(const QString& value, const QString& side, const char *state);

	QLabel *m_title;
	QLabel *m_note;
	QLabel *m_value;
	QLabel *m_before;
};

#endif // __SCHEDULERVALUETILE_H
