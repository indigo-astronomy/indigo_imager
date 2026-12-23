// Copyright (c) 2026 Rumen G.Bogdanovski
// All rights reserved.
//
// You can use this software under the terms of 'INDIGO Astronomy
// open-source license'
// (see https://github.com/indigo-astronomy/indigo/blob/master/LICENSE.md).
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


#ifndef __SCHEDULERORBITEDITOR_H
#define __SCHEDULERORBITEDITOR_H

#include <QDialog>
#include <QMap>

class QComboBox;
class QDoubleSpinBox;
class QDateTimeEdit;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

/* Edits the value of @orbit element by element: the perihelion form 'q e i node peri T [epoch]' of the
   comets and the mean anomaly form 'a e i node peri M epoch' of the asteroids, each element in its field
   with its unit and range in it. The value of the task fills the fields; unchanged, a line of MPCORB.DAT or
   CometEls.txt is kept as it was. */
class SchedulerOrbitEditor : public QDialog {
	Q_OBJECT

public:
	explicit SchedulerOrbitEditor(QWidget *parent = nullptr);

	/* the value of @orbit to edit, empty for a new one */
	void setValue(const QString& value);
	/* the value of @orbit: the text it was loaded from while the fields are not changed, else the elements by keyword */
	QString value() const;
	/* the name of the object found by name, empty without */
	QString foundName() const { return m_found_name; }

	/* the julian date of a date and time in TT, and back */
	static double julianDate(const QDateTime& time);
	static QDateTime dateTime(double jd);

private:
	enum Element { Q, A, E, I, NODE, PERI, T, M, EPOCH };

	bool perihelionForm() const;
	/* the fields from the text, true if it is an orbit */
	bool load(const QString& text);
	void changeForm();
	void edited();
	void update();
	QString fieldsText() const;
	void setRowVisible(Element element, bool visible);

	QComboBox *m_form;
	QMap<int, QDoubleSpinBox *> m_numbers;
	QDateTimeEdit *m_tp;
	QDateTimeEdit *m_epoch;
	QCheckBox *m_has_epoch;
	QMap<int, QList<QWidget *>> m_rows;
	QLabel *m_status;
	QLineEdit *m_value;
	QPushButton *m_ok;
	QString m_text;			// the text the fields were loaded from
	bool m_from_text = false;	// the fields are as loaded from m_text
	bool m_updating = false;
	bool m_perihelion = true;	// the form the fields are in
	QString m_found_name;
};

#endif // __SCHEDULERORBITEDITOR_H
