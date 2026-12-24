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


#include "SchedulerOrbitSearch.h"
#include "SchedulerOrbit.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QTextStream>
#include <QUrl>
#include <QtConcurrent>
#include <cmath>

#define SBDB_URL "https://ssd-api.jpl.nasa.gov/sbdb.api"
#define HORIZONS_URL "https://ssd.jpl.nasa.gov/api/horizons.api"
#define NETWORK_TIMEOUT 20000

static QString s_files_config;

void SchedulerOrbitSearch::setFilesConfig(const QString& path) {
	s_files_config = path;
}

static QStringList s_files;
static bool s_files_read = false;

QStringList SchedulerOrbitSearch::files() {
	if (!s_files_read && !s_files_config.isEmpty()) {
		s_files_read = true;
		QFile file(s_files_config);
		if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
			QTextStream in(&file);
			while (!in.atEnd()) {
				QString line = in.readLine().trimmed();
				if (!line.isEmpty()) s_files.append(line);
			}
		}
	}
	return s_files;
}

void SchedulerOrbitSearch::setFiles(const QStringList& files) {
	s_files = files;
	s_files_read = true;
	if (s_files_config.isEmpty()) {
		return;
	}
	QFile file(s_files_config);
	if (files.isEmpty()) {
		file.remove();
	} else if (file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
		QTextStream out(&file);
		for (const QString& path : files) out << path << "\n";
	}
}

QList<SchedulerOrbitFound> SchedulerOrbitSearch::searchFile(const QString& path, const QString& text, int limit) {
	QList<SchedulerOrbitFound> found;
	QString wanted = text.trimmed();
	QFile file(path);
	if (wanted.isEmpty() || !file.open(QIODevice::ReadOnly)) {
		return found;
	}
	QByteArray needle = wanted.toLower().toUtf8();
	QString source = QFileInfo(path).fileName();
	while (!file.atEnd() && found.size() < limit) {
		QByteArray line = file.readLine();
		// most lines are not it: a quick look before they are read
		if (!line.toLower().contains(needle)) {
			continue;
		}
		QString value = QString::fromLatin1(line);
		while (value.endsWith('\n') || value.endsWith('\r') || value.endsWith(' ')) value.chop(1);
		SchedulerOrbit orbit = SchedulerOrbit::parse(value);
		if (!orbit.valid()) {
			continue;
		}
		// the text in the name, not in the numbers of the elements
		if (!orbit.name.contains(wanted, Qt::CaseInsensitive) && !orbit.designation.contains(wanted, Qt::CaseInsensitive)) {
			continue;
		}
		found.append({ orbit.name.isEmpty() ? orbit.designation : orbit.name, value.trimmed(), source, QString() });
	}
	return found;
}

/* the value of @orbit from the elements: the perihelion form for a comet and an open orbit, the mean anomaly form for an asteroid */
static QString elements_text(bool comet, const QMap<QString, double>& el, double epoch) {
	auto has = [&el](std::initializer_list<const char *> names) {
		for (const char *name : names) if (!el.contains(name)) return false;
		return true;
	};
	if (!has({ "e", "i", "om", "w" })) {
		return QString();
	}
	double e = el["e"];
	if (!comet && e < 1 && has({ "a", "ma" }) && epoch > 0) {
		return SchedulerOrbit::meanAnomalyText(el["a"], e, el["i"], el["om"], el["w"], el["ma"], epoch);
	}
	if (has({ "q", "tp" })) {
		return SchedulerOrbit::perihelionText(el["q"], e, el["i"], el["om"], el["w"], el["tp"], epoch);
	}
	return QString();
}

QList<SchedulerOrbitFound> SchedulerOrbitSearch::fromSbdb(const QByteArray& json, QString *message, QString *spkid, bool *comet) {
	QList<SchedulerOrbitFound> found;
	QJsonObject root = QJsonDocument::fromJson(json).object();
	message->clear();
	spkid->clear();
	*comet = false;
	if (root.contains("list")) {
		for (const QJsonValue& value : root["list"].toArray()) {
			QJsonObject object = value.toObject();
			found.append({ object["name"].toString(), QString(), "JPL", object["pdes"].toString() });
		}
		return found;
	}
	QJsonObject object = root["object"].toObject(), orbit = root["orbit"].toObject();
	if (object.isEmpty() || orbit.isEmpty()) {
		*message = root["message"].toString();
		if (message->isEmpty()) *message = "JPL sent no object";
		return found;
	}
	QMap<QString, double> el;
	for (const QJsonValue& value : orbit["elements"].toArray()) {
		QJsonObject element = value.toObject();
		bool ok;
		double number = element["value"].toString().toDouble(&ok);
		if (ok && std::isfinite(number)) el[element["name"].toString()] = number;
	}
	*comet = object["kind"].toString().startsWith('c');
	*spkid = object["spkid"].toString();
	QString name = object["shortname"].toString();
	if (name.isEmpty()) name = object["fullname"].toString();
	if (name.isEmpty()) name = object["des"].toString();
	QString elements = elements_text(*comet, el, orbit["epoch"].toString().toDouble());
	if (elements.isEmpty()) {
		*message = QString("JPL has no orbital elements of %1").arg(name);
		return found;
	}
	found.append({ name, elements, "JPL", QString() });
	return found;
}

QString SchedulerOrbitSearch::fromHorizons(const QByteArray& json, bool comet) {
	QString result = QJsonDocument::fromJson(json).object()["result"].toString();
	int start = result.indexOf("$$SOE"), end = result.indexOf("$$EOE");
	if (start < 0 || end < start) {
		return QString();
	}
	// the names of the columns are in the line with JDTDB before the data
	int header_end = result.lastIndexOf("JDTDB", start);
	if (header_end < 0) {
		return QString();
	}
	int header_start = result.lastIndexOf('\n', header_end) + 1;
	QStringList names = result.mid(header_start, result.indexOf('\n', header_end) - header_start).split(',');
	QStringList values = result.mid(start + 5, end - start - 5).trimmed().split('\n').value(0).split(',');
	static const QMap<QString, QString> keys = { { "EC", "e" }, { "QR", "q" }, { "IN", "i" }, { "OM", "om" }, { "W", "w" }, { "Tp", "tp" }, { "MA", "ma" }, { "A", "a" } };
	QMap<QString, double> el;
	double epoch = 0;
	for (int k = 0; k < names.size() && k < values.size(); k++) {
		QString name = names[k].trimmed();
		bool ok;
		double number = values[k].trimmed().toDouble(&ok);
		if (!ok || !std::isfinite(number)) continue;
		if (name == "JDTDB") epoch = number;
		else if (keys.contains(name)) el[keys[name]] = number;
	}
	if (epoch <= 0) {
		return QString();
	}
	return elements_text(comet, el, epoch);
}

SchedulerOrbitSearch::SchedulerOrbitSearch(QWidget *parent) : QDialog(parent) {
	setWindowTitle("Find Orbital Elements");
	setObjectName("SchedulerOrbitSearch");
	QGridLayout *layout = new QGridLayout(this);
	int row = 0;

	layout->addWidget(new QLabel("Comet or asteroid:"), row, 0);
	m_search = new QLineEdit();
	m_search->setObjectName("SchedulerOrbitSearch_name");
	m_search->setPlaceholderText("e.g. 12P, C/2023 A3, Eros, 2024 YR4");
	m_search->setClearButtonEnabled(true);
	m_search->setMinimumWidth(320);
	layout->addWidget(m_search, row, 1);
	QPushButton *search = new QPushButton("Search");
	search->setObjectName("SchedulerOrbitSearch_search");
	search->setAutoDefault(false);
	layout->addWidget(search, row++, 2);

	m_online = new QCheckBox("Online at JPL");
	m_online->setObjectName("SchedulerOrbitSearch_online");
	m_online->setChecked(true);
	m_online->setToolTip("Find the object in the Small-Body Database of JPL and get its osculating elements of today from JPL Horizons.\nThe name typed is sent to JPL.");
	layout->addWidget(m_online, row, 1);
	m_files = new QPushButton("Element files");
	m_files->setObjectName("SchedulerOrbitSearch_files");
	m_files->setAutoDefault(false);
	QMenu *files_menu = new QMenu(m_files);
	files_menu->addAction("Choose files...", this, &SchedulerOrbitSearch::chooseFiles);
	files_menu->addAction("Forget the files", this, [this]() {
		setFiles(QStringList());
		updateFilesTip();
	});
	m_files->setMenu(files_menu);
	layout->addWidget(m_files, row++, 2);

	m_list = new QListWidget();
	m_list->setObjectName("SchedulerOrbitSearch_list");
	m_list->setMinimumHeight(160);
	layout->addWidget(m_list, row++, 0, 1, 3);

	m_details = new QLabel();
	m_details->setObjectName("SchedulerOrbitSearch_details");
	m_details->setWordWrap(true);
	m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_details->setMinimumHeight(m_details->fontMetrics().lineSpacing() * 3);
	m_details->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	layout->addWidget(m_details, row++, 0, 1, 3);

	m_status = new QLabel("Type the name or the designation and press Enter.");
	m_status->setObjectName("SchedulerOrbitSearch_status");
	m_status->setWordWrap(true);
	layout->addWidget(m_status, row++, 0, 1, 3);

	QDialogButtonBox *buttons = new QDialogButtonBox();
	m_use = buttons->addButton("Use", QDialogButtonBox::AcceptRole);
	m_use->setObjectName("SchedulerOrbitSearch_use");
	m_use->setEnabled(false);
	m_use->setAutoDefault(false);
	QPushButton *close = buttons->addButton(QDialogButtonBox::Close);
	close->setObjectName("SchedulerOrbitSearch_close");
	close->setAutoDefault(false);
	layout->addWidget(buttons, row++, 0, 1, 3);
	layout->setColumnStretch(1, 1);

	m_network = new QNetworkAccessManager(this);

	connect(m_search, &QLineEdit::returnPressed, this, &SchedulerOrbitSearch::search);
	connect(search, &QPushButton::clicked, this, &SchedulerOrbitSearch::search);
	connect(m_list, &QListWidget::currentItemChanged, this, &SchedulerOrbitSearch::showSelected);
	connect(m_list, &QListWidget::itemActivated, this, &SchedulerOrbitSearch::use);
	connect(m_use, &QPushButton::clicked, this, [this]() { use(m_list->currentItem()); });
	connect(close, &QPushButton::clicked, this, &QDialog::reject);
	updateFilesTip();
}

void SchedulerOrbitSearch::setText(const QString& text) {
	m_search->setText(text);
}

void SchedulerOrbitSearch::showEvent(QShowEvent *event) {
	QDialog::showEvent(event);
	m_search->setFocus();
	m_search->selectAll();
}

void SchedulerOrbitSearch::setStatus(const QString& text) {
	m_status->setText(text);
}

void SchedulerOrbitSearch::search() {
	QString text = m_search->text().trimmed();
	m_generation++;
	m_pending = 0;
	m_notes.clear();
	m_list->clear();
	m_details->clear();
	if (text.isEmpty()) {
		setStatus("Type the name or the designation of a comet or an asteroid.");
		return;
	}
	QStringList paths = files();
	if (!m_online->isChecked() && paths.isEmpty()) {
		setStatus("Check Online at JPL, or choose element files of the Minor Planet Center to search.");
		return;
	}
	if (!paths.isEmpty()) {
		m_pending++;
		int generation = m_generation;
		QFutureWatcher<QList<SchedulerOrbitFound>> *watcher = new QFutureWatcher<QList<SchedulerOrbitFound>>(this);
		connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, paths]() {
			watcher->deleteLater();
			if (generation != m_generation) return;
			QList<SchedulerOrbitFound> found = watcher->result();
			addFound(found);
			if (found.isEmpty()) {
				QStringList names;
				for (const QString& path : paths) names.append(QFileInfo(path).fileName());
				m_notes.append(QString("Not in %1.").arg(names.join(", ")));
			}
			finishedOne();
		});
		watcher->setFuture(QtConcurrent::run([paths, text]() {
			QList<SchedulerOrbitFound> found;
			for (const QString& path : paths) found += searchFile(path, text);
			return found;
		}));
	}
	if (m_online->isChecked()) {
		lookup(text, false);
	}
	setStatus("Searching...");
}

/* every value percent encoded, also the = ; + and quotes of the commands of Horizons */
static QNetworkRequest jpl_request(const char *base, const QList<QPair<QString, QString>>& items) {
	QStringList query;
	for (const auto& item : items) {
		query.append(item.first + "=" + QString::fromLatin1(QUrl::toPercentEncoding(item.second)));
	}
	QUrl url(base);
	url.setQuery(query.join("&"), QUrl::StrictMode);
	QNetworkRequest request(url);
	request.setTransferTimeout(NETWORK_TIMEOUT);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	return request;
}

void SchedulerOrbitSearch::lookup(const QString& designation, bool use) {
	m_pending++;
	int generation = m_generation;
	QNetworkReply *reply = m_network->get(jpl_request(SBDB_URL, { { "sstr", designation }, { "full-prec", "1" } }));
	connect(reply, &QNetworkReply::finished, this, [this, reply, generation, designation, use]() {
		reply->deleteLater();
		if (generation != m_generation) return;
		QByteArray data = reply->readAll();
		// SBDB answers an unknown object with an error status and a message
		if (reply->error() != QNetworkReply::NoError && !data.trimmed().startsWith('{')) {
			QString note = QString("JPL can not be reached: %1.").arg(reply->errorString());
			if (files().isEmpty()) note += " Choose element files of the Minor Planet Center to search without the network.";
			m_notes.append(note);
			finishedOne();
			return;
		}
		QString message, spkid;
		bool comet;
		QList<SchedulerOrbitFound> found = fromSbdb(data, &message, &spkid, &comet);
		if (found.isEmpty()) {
			m_notes.append(QString("JPL: %1.").arg(message.isEmpty() ? "nothing found" : message));
		} else if (found.first().elements.isEmpty()) {
			addFound(found);
			m_notes.append(QString("%1 objects match '%2' at JPL: pick one.").arg(found.size()).arg(designation));
		} else {
			horizons(found.first(), spkid, comet, use);
		}
		finishedOne();
	});
}

void SchedulerOrbitSearch::horizons(const SchedulerOrbitFound& sbdb, const QString& spkid, bool comet, bool use) {
	m_pending++;
	int generation = m_generation;
	// the elements osculating at 0h of today, a comet at its apparition closest to it
	double jd = SchedulerOrbit::julianDateOf(QDateTime::currentSecsSinceEpoch());
	double today = std::floor(jd - 0.5) + 0.5;
	QList<QPair<QString, QString>> query = {
		{ "format", "json" },
		{ "COMMAND", QString("'DES=%1;%2'").arg(spkid, comet ? "CAP;NOFRAG" : "") },
		{ "EPHEM_TYPE", "ELEMENTS" },
		{ "CENTER", "'500@10'" },
		{ "TLIST", QString("'%1'").arg(today, 0, 'f', 1) },
		{ "OBJ_DATA", "NO" },
		{ "REF_PLANE", "ECLIPTIC" },
		{ "REF_SYSTEM", "J2000" },
		{ "OUT_UNITS", "AU-D" },
		{ "CSV_FORMAT", "YES" }
	};
	QNetworkReply *reply = m_network->get(jpl_request(HORIZONS_URL, query));
	connect(reply, &QNetworkReply::finished, this, [this, reply, generation, sbdb, comet, use]() {
		reply->deleteLater();
		if (generation != m_generation) return;
		SchedulerOrbitFound found = sbdb;
		QString elements = reply->error() == QNetworkReply::NoError ? fromHorizons(reply->readAll(), comet) : QString();
		if (elements.isEmpty()) {
			m_notes.append(QString("JPL Horizons has no elements of %1 for today: the elements of the database are used.").arg(sbdb.name));
		} else {
			found.elements = elements;
		}
		addFound({ found });
		if (use) {
			QListWidgetItem *item = m_list->item(m_list->count() - 1);
			m_list->setCurrentItem(item);
			this->use(item);
		}
		finishedOne();
	});
}

void SchedulerOrbitSearch::finishedOne() {
	if (--m_pending > 0) {
		return;
	}
	m_pending = 0;
	QStringList text = m_notes;
	int ready = 0;
	for (int k = 0; k < m_list->count(); k++) {
		if (!m_list->item(k)->data(Qt::UserRole).toString().isEmpty()) ready++;
	}
	if (ready > 0) {
		text.prepend(ready == 1 ? "Found one, Use puts its elements into the task." : QString("Found %1, pick one and Use it.").arg(ready));
	} else if (m_list->count() == 0 && text.isEmpty()) {
		text.append("Nothing found.");
	}
	setStatus(text.join("\n"));
	if (m_list->count() > 0 && !m_list->currentItem()) {
		m_list->setCurrentRow(0);
	}
}

void SchedulerOrbitSearch::addFound(const QList<SchedulerOrbitFound>& found) {
	for (const SchedulerOrbitFound& one : found) {
		QListWidgetItem *item = new QListWidgetItem(QString("%1  (%2)").arg(one.name, one.source));
		item->setData(Qt::UserRole, one.elements);
		item->setData(Qt::UserRole + 1, one.name);
		item->setData(Qt::UserRole + 2, one.lookup);
		item->setData(Qt::UserRole + 3, one.source);
		m_list->addItem(item);
	}
}

void SchedulerOrbitSearch::showSelected() {
	QListWidgetItem *item = m_list->currentItem();
	m_use->setEnabled(item != nullptr);
	if (!item) {
		m_details->clear();
		return;
	}
	QString elements = item->data(Qt::UserRole).toString();
	if (elements.isEmpty()) {
		m_details->setText(QString("Use gets the elements of %1 from JPL.").arg(item->data(Qt::UserRole + 1).toString()));
		return;
	}
	SchedulerOrbit orbit = SchedulerOrbit::parse(elements);
	QString text = orbit.valid() ? orbit.summary() : "The scheduler will refuse them: " + orbit.error;
	m_details->setText(text + "\n" + elements);
}

void SchedulerOrbitSearch::use(QListWidgetItem *item) {
	if (!item) {
		return;
	}
	QString elements = item->data(Qt::UserRole).toString();
	if (elements.isEmpty()) {
		// one of the objects matched at JPL: its elements first
		QString designation = item->data(Qt::UserRole + 2).toString();
		m_generation++;
		m_pending = 0;
		m_notes.clear();
		m_list->clear();
		setStatus(QString("Getting the elements of %1 from JPL...").arg(designation));
		lookup(designation, true);
		return;
	}
	if (!SchedulerOrbit::parse(elements).valid()) {
		return;
	}
	m_selected_name = item->data(Qt::UserRole + 1).toString();
	m_selected_elements = elements;
	accept();
}

void SchedulerOrbitSearch::chooseFiles() {
	QStringList current = files();
	QString dir = current.isEmpty() ? QDir::homePath() : QFileInfo(current.first()).absolutePath();
	QStringList chosen = QFileDialog::getOpenFileNames(this, "Element files of the Minor Planet Center", dir, "MPC element files (*.txt *.dat *.DAT);;All files (*)");
	if (chosen.isEmpty()) {
		return;
	}
	setFiles(chosen);
	updateFilesTip();
}

void SchedulerOrbitSearch::updateFilesTip() {
	QStringList paths = files();
	QString tip = "Search MPCORB.DAT, CometEls.txt or other files of the Minor Planet Center in their format, also without the network:\n"
		"CometEls.txt from https://minorplanetcenter.net/iau/MPCORB/CometEls.txt\n"
		"MPCORB.DAT from https://minorplanetcenter.net/iau/MPCORB/MPCORB.DAT.gz, unpacked";
	tip += paths.isEmpty() ? "\n\nNo files chosen." : "\n\nSearched:\n" + paths.join("\n");
	m_files->setToolTip(tip);
	m_files->setText(paths.isEmpty() ? "Element files" : QString("Element files (%1)").arg(paths.size()));
	// the style sheet of Ain gives a button a minimum width of its own and no room for the arrow of the menu,
	// the text was cut: the minimum of this one is its text and the arrow
	m_files->setStyleSheet(QString("QPushButton { min-width: %1px; }").arg(m_files->fontMetrics().horizontalAdvance(m_files->text()) + 2 * m_files->fontMetrics().height()));
}
