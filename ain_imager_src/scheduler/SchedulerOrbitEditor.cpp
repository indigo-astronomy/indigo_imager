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


#include "SchedulerOrbitEditor.h"
#include "SchedulerOrbit.h"
#include "SchedulerOrbitSearch.h"
#include "widget_state.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QIcon>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <cmath>

/* the mean motion of the Gaussian constant, degrees a day at 1 AU */
#define MEAN_MOTION_1AU 0.9856076686

double SchedulerOrbitEditor::julianDate(const QDateTime& time) {
	return time.toMSecsSinceEpoch() / 86400000.0 + 2440587.5;
}

QDateTime SchedulerOrbitEditor::dateTime(double jd) {
	return QDateTime::fromMSecsSinceEpoch(std::llround((jd - 2440587.5) * 86400000.0), Qt::UTC);
}

/* the number without trailing zeros, typed with all the decimals */
class ElementSpinBox : public QDoubleSpinBox {
public:
	QString textFromValue(double value) const override {
		QString text = locale().toString(value, 'f', decimals());
		QString point = locale().decimalPoint();
		if (text.contains(point)) {
			while (text.endsWith('0')) text.chop(1);
			if (text.endsWith(point)) text.chop(1);
		}
		return text;
	}
};

static QDateTimeEdit *date_edit() {
	QDateTimeEdit *edit = new QDateTimeEdit();
	edit->setTimeSpec(Qt::UTC);
	// the dates of the elements are in TT
	edit->setDisplayFormat("yyyy-MM-dd HH:mm:ss 'TT'");
	edit->setCalendarPopup(true);
	// the Gregorian calendar of the edit and of the dates of the agent
	edit->setMinimumDateTime(QDateTime(QDate(1583, 1, 1), QTime(0, 0), Qt::UTC));
	edit->setMaximumDateTime(QDateTime(QDate(2999, 12, 31), QTime(23, 59, 59), Qt::UTC));
	return edit;
}

SchedulerOrbitEditor::SchedulerOrbitEditor(QWidget *parent) : QDialog(parent) {
	setWindowTitle("Orbital Elements");
	setObjectName("SchedulerOrbitEditor");
	QGridLayout *layout = new QGridLayout(this);
	// two elements in a row, each its title, symbol and field on one line, the unit is in the field
	const int COLUMNS = 2;
	auto column = [](int cell) { return cell * 4; };
	const int SPAN = column(COLUMNS) - 1;
	int row = 0;

	QHBoxLayout *form_row = new QHBoxLayout();
	form_row->addWidget(new QLabel("Form:"));
	m_form = new QComboBox();
	m_form->setObjectName("SchedulerOrbitEditor_form");
	m_form->addItem("q and T, perihelion (comets)");
	m_form->addItem("a and M, mean anomaly (asteroids)");
	m_form->setToolTip("The two forms of the elements by keyword of @orbit: 'q e i node peri T [epoch]' or 'a e i node peri M epoch'.\nA change of the form converts the elements, an open orbit (e of 1 or more) has only the perihelion form.");
	form_row->addWidget(m_form);
	form_row->addStretch(1);
	QPushButton *lookup = new QPushButton("Find...");
	lookup->setIcon(QIcon(":resource/find.png"));
	lookup->setObjectName("SchedulerOrbitEditor_lookup");
	lookup->setToolTip("Find the elements of a comet or an asteroid by name or designation, at JPL or in the element files of the Minor Planet Center");
	lookup->setAutoDefault(false);
	form_row->addWidget(lookup);
	layout->addLayout(form_row, row++, 0, 1, SPAN);

	// the cell of each element, q and a, T and M share one, the other is hidden
	struct Number { Element element; int cell; const char *symbol, *title, *keyword, *unit; double min, max; int decimals; };
	const Number numbers[] = {
		{ Q, 0, "q", "Perihelion distance", "q", "AU", 0, 1000000, 9 },
		{ A, 0, "a", "Semi-major axis", "a", "AU", 0, 1000000, 9 },
		{ E, 1, "e", "Eccentricity", "e", "", 0, 100, 9 },
		{ I, 2, "i", "Inclination", "i", "°", 0, 180, 6 },
		{ NODE, 3, "Ω", "Ascending node", "node", "°", -360, 360, 6 },
		{ PERI, 4, "ω", "Argument of perihelion", "peri", "°", -360, 360, 6 },
		{ T, 5, "T", "Time of perihelion", "T", "TT", 0, 0, 0 },
		{ M, 5, "M", "Mean anomaly at the epoch", "M", "°", -360, 360, 6 },
	};
	for (const Number& number : numbers) {
		QLabel *symbol = new QLabel(QString("<b>%1</b>").arg(number.symbol));
		QLabel *title = new QLabel(number.title);
		QWidget *field;
		if (number.element == T) {
			m_tp = date_edit();
			field = m_tp;
			connect(m_tp, &QDateTimeEdit::dateTimeChanged, this, &SchedulerOrbitEditor::edited);
		} else {
			QDoubleSpinBox *spin = new ElementSpinBox();
			spin->setDecimals(number.decimals);
			spin->setRange(number.min, number.max);
			if (*number.unit) spin->setSuffix(QString(number.unit) == "°" ? "°" : QString(" ") + number.unit);
			spin->setMinimumWidth(140);
			m_numbers[number.element] = spin;
			field = spin;
			connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SchedulerOrbitEditor::edited);
		}
		field->setObjectName(QString("SchedulerOrbitEditor_%1").arg(number.keyword));
		field->setToolTip(QString("%1, '%2' in @orbit").arg(number.title, number.keyword));
		int line = row + number.cell / COLUMNS;
		int col = column(number.cell % COLUMNS);
		layout->addWidget(title, line, col);
		layout->addWidget(symbol, line, col + 1);
		layout->addWidget(field, line, col + 2);
		m_rows[number.element] = { symbol, title, field };
	}
	row += 3;
	m_has_epoch = new QCheckBox("Epoch of the elements");
	m_has_epoch->setObjectName("SchedulerOrbitEditor_has_epoch");
	m_has_epoch->setToolTip("The date the elements are for, 'epoch' in @orbit: the scheduler warns when it is long before or after the night.\nThe mean anomaly is for it, the perihelion form may be without.");
	m_epoch = date_edit();
	m_epoch->setObjectName("SchedulerOrbitEditor_epoch");
	connect(m_has_epoch, &QCheckBox::toggled, this, [this](bool on) {
		m_epoch->setEnabled(on);
		edited();
	});
	connect(m_epoch, &QDateTimeEdit::dateTimeChanged, this, &SchedulerOrbitEditor::edited);
	layout->addWidget(m_has_epoch, row, 0, 1, 2);
	layout->addWidget(m_epoch, row++, 2);
	for (int cell = 0; cell < COLUMNS; cell++) {
		layout->setColumnStretch(column(cell) + 2, 1);
		if (cell > 0) layout->setColumnMinimumWidth(column(cell) - 1, 16);
	}
	layout->setRowMinimumHeight(row++, 8);

	QHBoxLayout *value_row = new QHBoxLayout();
	value_row->addWidget(new QLabel("@orbit:"));
	m_value = new QLineEdit();
	m_value->setObjectName("SchedulerOrbitEditor_value");
	m_value->setReadOnly(true);
	m_value->setToolTip("The value of @orbit the task gets");
	value_row->addWidget(m_value, 1);
	layout->addLayout(value_row, row++, 0, 1, SPAN);

	m_status = new QLabel();
	m_status->setObjectName("SchedulerOrbitEditor_status");
	m_status->setWordWrap(true);
	m_status->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	// room for the summary and a warning, wrapped
	m_status->setMinimumHeight(m_status->fontMetrics().lineSpacing() * 3 + 4);
	layout->addWidget(m_status, row++, 0, 1, SPAN);
	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	m_ok = buttons->button(QDialogButtonBox::Ok);
	m_ok->setObjectName("SchedulerOrbitEditor_ok");
	buttons->button(QDialogButtonBox::Cancel)->setObjectName("SchedulerOrbitEditor_cancel");
	layout->addWidget(buttons, row++, 0, 1, SPAN);
	setMinimumWidth(900);

	connect(m_form, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SchedulerOrbitEditor::changeForm);
	connect(lookup, &QPushButton::clicked, this, [this]() {
		SchedulerOrbitSearch search(this);
		if (search.exec() == QDialog::Accepted && load(search.selectedElements())) {
			m_found_name = search.selectedName();
			update();
		}
	});
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	setValue(QString());
}

bool SchedulerOrbitEditor::perihelionForm() const {
	return m_form->currentIndex() == 0;
}

void SchedulerOrbitEditor::setRowVisible(Element element, bool visible) {
	for (QWidget *widget : m_rows[element]) widget->setVisible(visible);
}

void SchedulerOrbitEditor::setValue(const QString& value) {
	m_text = value.trimmed();
	m_found_name.clear();
	if (m_text.isEmpty() || !load(m_text)) {
		// a new orbit, or one that is not: the fields from today
		m_updating = true;
		m_form->setCurrentIndex(0);
		m_perihelion = true;
		for (QDoubleSpinBox *spin : m_numbers) spin->setValue(0);
		QDateTime today(QDate::currentDate(), QTime(0, 0), Qt::UTC);
		m_tp->setDateTime(today);
		m_epoch->setDateTime(today);
		m_has_epoch->setChecked(false);
		m_has_epoch->setEnabled(true);
		m_epoch->setEnabled(false);
		setRowVisible(Q, true);
		setRowVisible(T, true);
		setRowVisible(A, false);
		setRowVisible(M, false);
		m_updating = false;
		// an orbit the agent refuses stays the value, the status says why
		m_text = value.trimmed();
		m_from_text = true;
	}
	update();
}

bool SchedulerOrbitEditor::load(const QString& text) {
	SchedulerOrbit orbit = SchedulerOrbit::parse(text);
	if (!orbit.valid()) {
		return false;
	}
	bool perihelion = orbit.kind == SchedulerOrbit::Comet || orbit.kind == SchedulerOrbit::Perihelion;
	m_updating = true;
	m_form->setCurrentIndex(perihelion ? 0 : 1);
	m_perihelion = perihelion;
	m_numbers[Q]->setValue(orbit.q);
	m_numbers[A]->setValue(orbit.a);
	m_numbers[E]->setValue(orbit.e);
	m_numbers[I]->setValue(orbit.i);
	m_numbers[NODE]->setValue(orbit.node);
	m_numbers[PERI]->setValue(orbit.peri);
	m_numbers[M]->setValue(orbit.m);
	if (orbit.tp > 0) m_tp->setDateTime(dateTime(orbit.tp));
	m_has_epoch->setChecked(orbit.epoch > 0 || !perihelion);
	m_has_epoch->setEnabled(perihelion);
	m_epoch->setEnabled(m_has_epoch->isChecked());
	if (orbit.epoch > 0) m_epoch->setDateTime(dateTime(orbit.epoch));
	setRowVisible(Q, perihelion);
	setRowVisible(T, perihelion);
	setRowVisible(A, !perihelion);
	setRowVisible(M, !perihelion);
	m_updating = false;
	m_text = text.trimmed();
	m_from_text = true;
	return true;
}

void SchedulerOrbitEditor::changeForm() {
	if (m_updating || perihelionForm() == m_perihelion) {
		return;
	}
	double e = m_numbers[E]->value();
	m_updating = true;
	if (!perihelionForm()) {
		if (e >= 1) {
			// an open orbit has no mean anomaly
			m_form->setCurrentIndex(0);
			m_updating = false;
			m_status->setText(QString("e %1 is an open orbit: it has only the perihelion form").arg(e));
			m_status->setStyleSheet(QString("color: %1;").arg(STATE_ALERT_TEXT.name()));
			return;
		}
		double a = m_numbers[Q]->value() / (1 - e);
		double epoch = m_has_epoch->isChecked() ? julianDate(m_epoch->dateTime()) : julianDate(QDateTime(QDate::currentDate(), QTime(0, 0), Qt::UTC));
		double m = a > 0 ? std::fmod(MEAN_MOTION_1AU / std::pow(a, 1.5) * (epoch - julianDate(m_tp->dateTime())), 360) : 0;
		if (m < 0) m += 360;
		m_numbers[A]->setValue(a);
		m_numbers[M]->setValue(m);
		m_epoch->setDateTime(dateTime(epoch));
		m_has_epoch->setChecked(true);
		m_has_epoch->setEnabled(false);
		m_epoch->setEnabled(true);
	} else {
		double a = m_numbers[A]->value();
		// the perihelion nearest to the epoch
		double m = std::fmod(m_numbers[M]->value(), 360);
		if (m > 180) m -= 360;
		if (m <= -180) m += 360;
		double epoch = julianDate(m_epoch->dateTime());
		m_numbers[Q]->setValue(a * (1 - e));
		if (a > 0) m_tp->setDateTime(dateTime(epoch - m / (MEAN_MOTION_1AU / std::pow(a, 1.5))));
		m_has_epoch->setEnabled(true);
	}
	m_perihelion = perihelionForm();
	setRowVisible(Q, m_perihelion);
	setRowVisible(T, m_perihelion);
	setRowVisible(A, !m_perihelion);
	setRowVisible(M, !m_perihelion);
	m_updating = false;
	edited();
}

void SchedulerOrbitEditor::edited() {
	if (m_updating) {
		return;
	}
	m_from_text = false;
	update();
}

QString SchedulerOrbitEditor::fieldsText() const {
	double epoch = m_has_epoch->isChecked() ? julianDate(m_epoch->dateTime()) : 0;
	if (perihelionForm()) {
		return SchedulerOrbit::perihelionText(m_numbers[Q]->value(), m_numbers[E]->value(), m_numbers[I]->value(), m_numbers[NODE]->value(), m_numbers[PERI]->value(), julianDate(m_tp->dateTime()), epoch);
	}
	return SchedulerOrbit::meanAnomalyText(m_numbers[A]->value(), m_numbers[E]->value(), m_numbers[I]->value(), m_numbers[NODE]->value(), m_numbers[PERI]->value(), m_numbers[M]->value(), epoch);
}

QString SchedulerOrbitEditor::value() const {
	return m_from_text ? m_text : fieldsText();
}

void SchedulerOrbitEditor::update() {
	QString text = value();
	m_value->setText(text);
	m_value->setCursorPosition(0);
	if (text.isEmpty()) {
		m_status->setText("Type the elements or find them by name.");
		m_status->setStyleSheet(QString());
		m_ok->setEnabled(false);
		return;
	}
	SchedulerOrbit orbit = SchedulerOrbit::parse(text);
	QColor color;
	QString status;
	if (!orbit.valid()) {
		status = "The scheduler will refuse it: " + orbit.error;
		color = STATE_ALERT_TEXT;
	} else {
		status = orbit.summary();
		if (!m_found_name.isEmpty() && orbit.name.isEmpty()) status = m_found_name + ", " + status;
		double days = orbit.daysFromEpoch(SchedulerOrbit::julianDateOf(QDateTime::currentSecsSinceEpoch()));
		// SCHEDULER_ORBIT_STALE_DAYS of the agent
		if (std::fabs(days) > 120) {
			status += QString("\nThe elements are for %1, %2 days %3: the positions may be off, get newer ones").arg(SchedulerOrbit::dateText(orbit.epoch)).arg(qRound(std::fabs(days))).arg(days > 0 ? "ago" : "from now");
			color = STATE_BUSY_TEXT;
		}
	}
	m_status->setText(status);
	m_status->setStyleSheet(color.isValid() ? QString("color: %1;").arg(color.name()) : QString());
	m_ok->setEnabled(orbit.valid());
}
