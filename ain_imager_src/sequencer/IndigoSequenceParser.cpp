// Copyright (c) 2025 Rumen G.Bogdanovski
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

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QDebug>
#include "SequenceItemModel.h"
#include "IndigoSequenceParser.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#define QT_SKIP_EMPTY_PARTS Qt::SkipEmptyParts
#else
#define QT_SKIP_EMPTY_PARTS QString::SkipEmptyParts
#endif


/* The Sequencer library never had clear_focus_selection(), the call is
   clear_focuser_selection(). Sequences saved with the old name are still loaded
   under the corrected one. */
static QString resolve_legacy_name(const QString &name) {
	if (name == SC_CLEAR_FOCUS_SELECTION_LEGACY) {
		return SC_CLEAR_FOCUS_SELECTION;
	}
	return name;
}

/* a comment alone on its line is parsed as a call of this object, its index in m_comments the parameter */
static const char COMMENT_OBJECT[] = "__sequence_comment__";

/* follows the open brackets of a line of code: strings and a trailing comment are skipped,
   the code of an omitted line after its //* counts */
static void follow_brackets(const QString& line, QString& open) {
	QString code = line.trimmed();
	if (code.startsWith("//*")) {
		code = code.mid(3);
	}
	QChar quote;
	for (int i = 0; i < code.length(); i++) {
		QChar c = code[i];
		if (!quote.isNull()) {
			if (c == '\\') i++;
			else if (c == quote) quote = QChar();
			continue;
		}
		if (c == '"' || c == '\'') {
			quote = c;
		} else if (c == '/' && i + 1 < code.length() && code[i + 1] == '/') {
			break;
		} else if (c == '(' || c == '{' || c == '[') {
			open.append(c);
		} else if ((c == ')' || c == '}' || c == ']') && !open.isEmpty()) {
			open.chop(1);
		}
	}
}

QVector<FunctionCall> IndigoSequenceParser::parse(QString code) const {
	m_unparsed.clear();
	m_comments.clear();
	return parseCode(code);
}

QVector<FunctionCall> IndigoSequenceParser::parseCode(QString code) const {
	const char lpMarker[] = "&<L*";
	const char rpMarker[] = "&>R*";
	const char commaMarker[] = "&C*";


	QString processedCode = "";
	QStringList lines = code.split('\n');
	QString open;	// the brackets open before the line
	for (const QString& line : lines) {
		// a regular comment (not a //* - omitted item) between statements becomes a marker call, it stays
		// in its place among the calls and is kept with the call after it; the markers of a nested repeat
		// are replaced already
		QString trimmed = line.trimmed();
		if (trimmed.startsWith("//") && !trimmed.startsWith("//*")) {
			if (open.isEmpty() || open.endsWith('{')) {
				processedCode += QString("%1.line(%2);\n").arg(COMMENT_OBJECT).arg(m_comments.size());
				m_comments.append(trimmed);
			} else {
				// in a call split over lines it is skipped, and the call can not be shown with it
				m_unparsed.append(trimmed);
			}
			continue;
		}
		follow_brackets(line, open);
		processedCode += line + "\n";
	}

	// replace parentheses and commas in strings with markers as they confuse
	// the parser (commas would otherwise split a single quoted argument into
	// multiple parameters, e.g. set_fits_header("OBJECT", "M31, Andromeda"))
	QRegularExpression stringRe(R"(\"[^\"]*\"|\'[^\']*\')");
	QRegularExpressionMatchIterator stringIt = stringRe.globalMatch(processedCode);

	while (stringIt.hasNext()) {
		QRegularExpressionMatch stringMatch = stringIt.next();
		QString originalStr = stringMatch.captured(0);
		QString replacedStr = originalStr;
		replacedStr.replace("(", lpMarker).replace(")", rpMarker).replace(",", commaMarker);
		processedCode.replace(originalStr, replacedStr);
	}

	QVector<FunctionCall> calls;
	// Updated regex pattern to capture optional "//*" at the beginning
	// The repeat body is matched with a recursive balanced-brace subpattern
	// ((?&brace), defined at the end) so that repeat blocks nested inside other
	// repeat blocks are captured whole instead of terminating at the first '}'.
	QRegularExpression re(R"((?:\/\/\*)?\s*((?:\w+)\.(?:\w+)\((?:[^)]*)\);|(?:\w+)\.repeat\((?:\d+),\s*function\s*\(\)\s*(?&brace)\);|var\s+(?:\w+)\s*=\s*new\s+Sequence\((?:\"[^\"]*\"|[\w.]+)?\);)(?(DEFINE)(?<brace>\{(?:[^{}]|(?&brace))*\})))");
	QRegularExpressionMatchIterator it = re.globalMatch(processedCode);

	auto keepUnparsed = [&](int from, int to) {
		QString gap = processedCode.mid(from, to - from).trimmed();
		if (!gap.isEmpty()) {
			gap.replace(lpMarker, "(").replace(rpMarker, ")").replace(commaMarker, ",");
			m_unparsed.append(gap);
		}
	};
	int parsedTo = 0;

	while (it.hasNext()) {
		QRegularExpressionMatch match = it.next();
		keepUnparsed(parsedTo, match.capturedStart(0));
		parsedTo = match.capturedEnd(0);
		QString fullCall = match.captured(0);
		QString callBody = match.captured(1);

		bool isOmitted = fullCall.trimmed().startsWith("//*");

		// Now parse the call body using the original regex
		QRegularExpression callRe(R"((\w+)\.(\w+)\(([^)]*)\);|(\w+)\.repeat\((\d+),\s*function\s*\(\)\s*\{((?:[^{}]|(?&brace))*)\}\);|var\s+(\w+)\s*=\s*new\s+Sequence\((\"[^\"]*\"|[\w.]+)?\);(?(DEFINE)(?<brace>\{(?:[^{}]|(?&brace))*\})))");
		QRegularExpressionMatch callMatch = callRe.match(callBody);

		FunctionCall call;
		call.omitted = isOmitted;

		if (!callMatch.captured(4).isEmpty()) {
			// Repeat function call with lambda
			call.objectName = callMatch.captured(4);
			call.functionName = "repeat";
			call.parameters.append(callMatch.captured(5)); // The repeat count
			call.parameters.append("lambda"); // Placeholder for the lambda function

			QString nestedCode = callMatch.captured(6).trimmed();
			// the //* of the closing "//* });" of an omitted repeat is not code of its body
			if (isOmitted && nestedCode.endsWith("//*")) {
				nestedCode.chop(3);
			}
			// the markers are restored here as the nested parse replaces them again
			nestedCode.replace(lpMarker, "(").replace(rpMarker, ")").replace(commaMarker, ",");
			call.nestedCalls = parseCode(nestedCode);

			// If the parent repeat is omitted, mark all nested calls as omitted
			if (isOmitted) {
				for (auto& nestedCall : call.nestedCalls) {
					if (!nestedCall.functionName.isEmpty()) {
						nestedCall.omitted = true;
					}
				}
			}
		} else if (!callMatch.captured(7).isEmpty()) {
			// Sequence object creation
			call.objectName = callMatch.captured(7);
			call.functionName = "Sequence";
			if (!callMatch.captured(8).isEmpty()) {
				QString name = callMatch.captured(8);
				// restore markers so parentheses/commas in the name round-trip
				name.replace(lpMarker, "(").replace(rpMarker, ")").replace(commaMarker, ",");
				call.parameters.append(name);
			}
		} else {
			// Regular function call
			call.objectName = callMatch.captured(1);
			call.functionName = resolve_legacy_name(callMatch.captured(2));
			QString params = callMatch.captured(3);
			call.parameters = params.split(',', QT_SKIP_EMPTY_PARTS);
			for (QString& param : call.parameters) {
				param = param.trimmed();
				// restore parentheses and commas in parameters
				param.replace(lpMarker, "(").replace(rpMarker, ")").replace(commaMarker, ",");
			}
		}

		calls.append(call);
	}
	keepUnparsed(parsedTo, processedCode.length());

	// the comments go to the call after them, the ones after the last call to a call without a function
	QVector<FunctionCall> result;
	QStringList comments;
	for (const FunctionCall& call : calls) {
		if (call.objectName == COMMENT_OBJECT && call.functionName == "line" && call.parameters.size() == 1) {
			comments.append(m_comments.value(call.parameters.first().toInt()));
			continue;
		}
		result.append(call);
		result.last().comments = comments;
		comments.clear();
	}
	if (!comments.isEmpty()) {
		FunctionCall end;
		end.omitted = false;
		end.comments = comments;
		result.append(end);
	}
	return result;
}

bool IndigoSequenceParser::validateCalls(const QVector<FunctionCall>& calls) const {
	const auto& widgetTypeMap = SequenceItemModel::instance().getWidgetTypes();

	for (const FunctionCall& call : calls) {
		if (call.functionName.isEmpty()) {
			// the comments at the end
			continue;
		}

		if (call.functionName == "start") {
			if (call.parameters.size() != 0) {
				emit validationError(QString("start() does not accept parameters"));
				return false;
			}
			continue;
		}

		if (call.functionName == "Sequence") {
			if (call.parameters.size() > 1) {
				emit validationError(QString("Sequence() accepts 0 or 1 parameter, got %1").arg(call.parameters.size()));
				return false;
			}
			continue;
		}

		if (call.functionName == "repeat") {
			if (!validateCalls(call.nestedCalls)) {
				return false;
			}
			if (call.parameters.size() != 2) {
				emit validationError(QString("repeat() accepts 2 parameters, got %1").arg(call.parameters.size()));
				return false;
			}
			continue;
		}

		if (!widgetTypeMap.contains(call.functionName)) {
			emit validationError(QString("%1() is not a valid function").arg(call.functionName));
			return false;
		}

		const auto& widgetInfo = widgetTypeMap[call.functionName];
		int required = SequenceItemModel::instance().requiredParameterCount(call.functionName);
		if (call.parameters.size() < required || call.parameters.size() > widgetInfo.parameters.size()) {
			if (required == widgetInfo.parameters.size()) {
				emit validationError(QString("%1() accepts %2 parameters, got %3")
					.arg(call.functionName)
					.arg(widgetInfo.parameters.size())
					.arg(call.parameters.size()));
			} else {
				emit validationError(QString("%1() accepts %2 to %3 parameters, got %4")
					.arg(call.functionName)
					.arg(required)
					.arg(widgetInfo.parameters.size())
					.arg(call.parameters.size()));
			}
			return false;
		}
	}

	return true;
}

QString IndigoSequenceParser::generate(const QVector<FunctionCall>& calls, int indent) const {
	QString script;
	QString indentStr(indent, '\t');

	for (const FunctionCall& call : calls) {
		// a comment is not omitted, the //* prefix would make it a step
		for (const QString& comment : call.comments) {
			script += indentStr + comment + "\n";
		}
		if (call.functionName.isEmpty()) {
			continue;
		}
		QString linePrefix = call.omitted ? indentStr + "//* " : indentStr;

		if (call.functionName == "repeat") {
			script += linePrefix + call.objectName + "." + call.functionName + "(" + call.parameters[0] + ", function() {\n";

			// If this repeat is disabled, all nested calls should be generated as disabled
			if (call.omitted) {
				// Create a temporary copy of nested calls with all marked as disabled
				QVector<FunctionCall> disabledNestedCalls = call.nestedCalls;
				for (auto& nestedCall : disabledNestedCalls) {
					nestedCall.omitted = true;
				}
				script += generate(disabledNestedCalls, indent + 1);
			} else {
				// Generate nested calls with the same indentation
				script += generate(call.nestedCalls, indent + 1);
			}

			script += linePrefix + "});\n";
		} else if (call.functionName == "Sequence") {
			// Constructor call
			script += linePrefix + "var " + call.objectName + " = new Sequence(" + call.parameters.join(", ").trimmed() + ");\n";
		} else {
			// Regular method call
			script += linePrefix + call.objectName + "." + call.functionName + "(" + call.parameters.join(", ").trimmed() + ");\n";
		}
	}

	return script;
}

/* A parameter as a value: quotes and escapes removed, numbers and sexagesimal
   values ("00:42:44.3", "-12:30") as numbers. */
static QVariant parameterValue(const QString& parameter) {
	QString text = parameter.trimmed();
	if (text.length() >= 2 && ((text.startsWith('"') && text.endsWith('"')) || (text.startsWith('\'') && text.endsWith('\'')))) {
		text = text.mid(1, text.length() - 2);
		text.replace("\\'", "'").replace("\\\"", "\"");
	}
	bool ok;
	double number = text.toDouble(&ok);
	if (ok) {
		return number;
	}
	static const QRegularExpression sexagesimal(R"(^\s*([+-]?)(\d+):(\d+)(?::(\d+(?:\.\d*)?))?\s*$)");
	QRegularExpressionMatch match = sexagesimal.match(text);
	if (match.hasMatch()) {
		double value = match.captured(2).toDouble() + match.captured(3).toDouble() / 60.0 + match.captured(4).toDouble() / 3600.0;
		return match.captured(1) == "-" ? -value : value;
	}
	if (text == "true" || text == "false") {
		return text == "true";
	}
	return text;
}

static bool sameParameter(const QString& a, const QString& b) {
	QVariant va = parameterValue(a);
	QVariant vb = parameterValue(b);
	if (va.type() == QVariant::Double && vb.type() == QVariant::Double) {
		// the editor shows RA and Dec to 0.1 second of time or arc
		return qAbs(va.toDouble() - vb.toDouble()) < 1e-4;
	}
	return va == vb;
}

QString IndigoSequenceParser::compareCalls(const QVector<FunctionCall>& a, const QVector<FunctionCall>& b) {
	QVector<FunctionCall> stepsA, stepsB;
	QStringList constructorA, constructorB;
	for (const FunctionCall& call : a) {
		if (call.functionName != "Sequence") stepsA.append(call);
		else constructorA += call.comments;
	}
	for (const FunctionCall& call : b) {
		if (call.functionName != "Sequence") stepsB.append(call);
		else constructorB += call.comments;
	}
	if (constructorA != constructorB) {
		return QString("the comments before the sequence can not be shown");
	}
	for (int i = 0; i < qMax(stepsA.size(), stepsB.size()); i++) {
		if (i >= stepsA.size()) {
			return QString("%1() is not in the original").arg(stepsB[i].functionName);
		}
		if (i >= stepsB.size()) {
			return QString("%1() can not be shown").arg(stepsA[i].functionName);
		}
		const FunctionCall& ca = stepsA[i];
		const FunctionCall& cb = stepsB[i];
		if (ca.comments != cb.comments) {
			return QString("the comment '%1' can not be shown").arg((ca.comments.isEmpty() ? cb.comments : ca.comments).value(0));
		}
		if (ca.functionName != cb.functionName) {
			return QString("%1() can not be shown").arg(ca.functionName);
		}
		if (ca.omitted != cb.omitted) {
			return QString("%1(): the omitted flag can not be shown").arg(ca.functionName);
		}
		if (ca.functionName == "repeat") {
			if (!sameParameter(ca.parameters.value(0), cb.parameters.value(0))) {
				return QString("repeat(%1) can not be shown").arg(ca.parameters.value(0));
			}
			QString nested = compareCalls(ca.nestedCalls, cb.nestedCalls);
			if (!nested.isEmpty()) {
				return nested;
			}
			continue;
		}
		if (ca.parameters.size() != cb.parameters.size()) {
			return QString("%1(%2) can not be shown").arg(ca.functionName, ca.parameters.join(", "));
		}
		for (int p = 0; p < ca.parameters.size(); p++) {
			if (!sameParameter(ca.parameters[p], cb.parameters[p])) {
				return QString("%1(): %2 can not be shown").arg(ca.functionName, ca.parameters[p]);
			}
		}
	}
	return QString();
}
