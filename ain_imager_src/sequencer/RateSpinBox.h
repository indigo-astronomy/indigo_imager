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

#ifndef __RATESPINBOX_H
#define __RATESPINBOX_H

#include <QDoubleSpinBox>
#include <QLineEdit>

/* A spin box of a track rate. The rates need many decimals, the zeros at their end are not shown.
   With a placeholder it can be empty as well, its value is 0 then. */
class RateSpinBox : public QDoubleSpinBox {
public:
	explicit RateSpinBox(QWidget *parent = nullptr) : QDoubleSpinBox(parent) {
		setDecimals(8);
	}

	/* the placeholder is shown until a rate is entered */
	void setPlaceholder(const QString& text) {
		lineEdit()->setPlaceholderText(text);
		m_can_be_empty = true;
		connect(lineEdit(), &QLineEdit::textEdited, this, [this](const QString& edited) { m_empty = edited.trimmed().isEmpty(); });
		connect(this, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) { if (value != 0) m_empty = false; });
		clearRate();
	}

	void clearRate() {
		setValue(0);
		m_empty = m_can_be_empty;
		lineEdit()->setText(textFromValue(0));
	}

	/* shows the rate, a 0 as well */
	void setRate(double rate) {
		m_empty = false;
		setValue(rate);
		lineEdit()->setText(textFromValue(value()));
	}

	QString textFromValue(double value) const override {
		if (m_empty && value == 0) return QString();
		QString text = QDoubleSpinBox::textFromValue(value);
		if (text.contains(locale().decimalPoint())) {
			while (text.endsWith(locale().zeroDigit())) text.chop(1);
			if (text.endsWith(locale().decimalPoint())) text.chop(1);
		}
		return text;
	}

	double valueFromText(const QString& text) const override {
		return m_can_be_empty && text.trimmed().isEmpty() ? 0 : QDoubleSpinBox::valueFromText(text);
	}

	QValidator::State validate(QString& text, int& pos) const override {
		return m_can_be_empty && text.trimmed().isEmpty() ? QValidator::Acceptable : QDoubleSpinBox::validate(text, pos);
	}

private:
	bool m_can_be_empty = false;
	bool m_empty = false;
};

#endif // __RATESPINBOX_H
