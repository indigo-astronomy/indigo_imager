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

#include "SchedulerHours.h"

#include <QRegularExpression>
#include <QtMath>
#include <cmath>

namespace SchedulerHours {

QString text(qint64 seconds, bool sign) {
	qint64 minutes = std::llround(seconds / 60.0);
	qint64 magnitude = qAbs(minutes);
	return QString("%1%2h%3").arg(minutes < 0 ? "-" : sign && minutes > 0 ? "+" : "").arg(magnitude / 60).arg(magnitude % 60, 2, 10, QChar('0'));
}

QString decimal(qint64 seconds) {
	// micro-hours are 3.6 ms, fine enough for a whole second
	QString value = QString::number(seconds / 3600.0, 'f', 6);
	while (value.endsWith('0')) value.chop(1);
	if (value.endsWith('.')) value.chop(1);
	return value == "-0" ? QString("0") : value;
}

bool parse(const QString& text, qint64 *seconds, bool sign) {
	static const QRegularExpression number(R"(^([+-]?)(\d+(?:[.,]\d*)?|[.,]\d+)$)");
	static const QRegularExpression time(R"(^([+-]?)(?:(\d+)\s*(?:h|:)\s*)?(?:(\d{1,2})\s*m?)?$)", QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression minutes(R"(^([+-]?)(\d+)\s*m$)", QRegularExpression::CaseInsensitiveOption);
	const QString value = text.trimmed();
	QString sign_text;
	double total;
	QRegularExpressionMatch match = number.match(value);
	if (match.hasMatch()) {
		sign_text = match.captured(1);
		total = match.captured(2).replace(',', '.').toDouble() * 3600;
	} else if ((match = minutes.match(value)).hasMatch()) {
		sign_text = match.captured(1);
		total = match.captured(2).toDouble() * 60;
	} else if ((match = time.match(value)).hasMatch() && !match.captured(2).isEmpty() && match.captured(3).toInt() < 60) {
		sign_text = match.captured(1);
		total = match.captured(2).toDouble() * 3600 + match.captured(3).toInt() * 60;
	} else {
		return false;
	}
	if ((!sign && !sign_text.isEmpty()) || total > MAX_HOURS * 3600.0) return false;
	*seconds = std::llround(total) * (sign_text == "-" ? -1 : 1);
	return true;
}

}
