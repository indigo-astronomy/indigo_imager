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

#ifndef __SCHEDULERSEMESTERSTRIP_H
#define __SCHEDULERSEMESTERSTRIP_H

#include <QWidget>

class QLabel;
class QProgressBar;
class SchedulerAccounting;

/* The current semester: its light, its ends and the time left, how much of it has passed, and the next one. */
class SchedulerSemesterStrip : public QWidget {
	Q_OBJECT
public:
	explicit SchedulerSemesterStrip(SchedulerAccounting *accounting, QWidget *parent = nullptr);

protected:
	void showEvent(QShowEvent *event) override;

private:
	void updateSemester();

	SchedulerAccounting *m_accounting;
	QLabel *m_name;
	QLabel *m_left;
	QProgressBar *m_passed;
	QLabel *m_next;
};

#endif // __SCHEDULERSEMESTERSTRIP_H
