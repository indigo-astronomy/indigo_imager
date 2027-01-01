// The widgets that know nothing of the projects: the filter field, the use bar, the table, and the semester strip.
#include "check.h"
#include "fake_agent.h"
#include "SchedulerAccounting.h"
#include "SchedulerFilterField.h"
#include "SchedulerProjectField.h"
#include "SchedulerSemesterStrip.h"
#include "SchedulerTable.h"
#include "SchedulerUsageBar.h"
#include "SchedulerValueTile.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QProgressBar>
#include <QSignalSpy>
#include <QTest>
#include <QTextDocumentFragment>
#include <QToolButton>

void testFilterField() {
	SchedulerFilterField field("Test", "Filter by name");
	field.show();
	QToolButton *clear = child<QToolButton>(&field, "TestClear");
	CHECK_TEXT(field.placeholderText(), "Filter by name");
	CHECK(!clear->isVisible());
	QTest::keyClicks(&field, "comet");
	CHECK(clear->isVisible());
	clear->click();
	CHECK(field.text().isEmpty() && !clear->isVisible());
	field.setText("x");
	QTest::keyClick(&field, Qt::Key_Escape);
	CHECK(field.text().isEmpty());
}

void testProjectField() {
	QWidget window;
	window.resize(700, 300);
	SchedulerProjectField field(&window);
	field.setGeometry(100, 10, 200, 26);
	window.show();
	window.activateWindow();
	field.setFocus();
	QAbstractItemView *list = field.lineEdit()->completer()->popup();
	auto shown = [&]() {
		settle();
		QStringList ids;
		for (int row = 0; list->isVisible() && row < list->model()->rowCount(); row++) ids << list->model()->index(row, 0).data().toString();
		return ids.join(" ");
	};
	auto type = [&](const QString& text) {
		list->hide();
		field.lineEdit()->clear();
		QTest::keyClicks(field.lineEdit(), text);
	};

	// without the accounting it takes any text
	CHECK(!field.isRequired());
	type("SURVEY-7");
	CHECK_TEXT(field.project(), "SURVEY-7");
	CHECK(!field.isUnknown());
	field.showPopup();
	CHECK(!list->isVisible());

	FakeAgent agent;
	agent.fill();
	agent.projects["2026b-040"].title = "Long period variable stars in the halo of the Andromeda galaxy";
	SchedulerAccounting accounting;
	agent.define = [&](const SchedulerProperty& property) { accounting.update(property); };
	agent.remove = [&](const QString& property) { accounting.remove(property); };
	agent.message = [&](const QString& property, const QString& text) { accounting.noteMessage(property, text); };
	QObject::connect(&accounting, &SchedulerAccounting::sendRequests, &agent, &FakeAgent::onRequests);
	accounting.setAgent(agent.device);
	QSignalSpy changed(&field, &SchedulerProjectField::changed);
	field.setAccounting(&accounting);
	agent.defineAll();
	accounting.flush();
	CHECK(!changed.isEmpty());
	CHECK_TEXT(field.project(), "SURVEY-7");
	CHECK(field.isUnknown());

	// the arrow lists all projects, whatever the text is, and leaves it
	QTest::mouseClick(&field, Qt::LeftButton, Qt::NoModifier, QPoint(field.width() - 6, field.height() / 2));
	CHECK_TEXT(shown(), "2026B-017 2026B-022 2026B-031 2026B-040 2026B-044 OUTREACH");
	CHECK_TEXT(field.project(), "SURVEY-7");
	// wider than the field, in the window
	CHECK(list->width() > field.width() && field.x() + list->width() <= window.width(), "%d", list->width());
	const int width = list->width();
	QModelIndex row = list->model()->index(2, 0);
	CHECK_TEXT(row.data(SchedulerProjectList::TitleRole).toString(), "Comets");
	CHECK_TEXT(row.data(SchedulerProjectList::TimeRole).toString(), "no time left");
	CHECK(row.data(SchedulerProjectList::NoTimeRole).toBool());
	CHECK_TEXT(list->model()->index(5, 0).data(SchedulerProjectList::TimeRole).toString(), "no hours");
	CHECK_TEXT(list->model()->index(4, 0).data(SchedulerProjectList::TimeRole).toString(), "10h55 left");
	CHECK(!list->model()->index(4, 0).data(SchedulerProjectList::NoTimeRole).toBool());
	// a time that changes while the list is open keeps it
	agent.projects["2026b-044"].used += 1;
	agent.defineTable();
	accounting.flush();
	CHECK_TEXT(shown(), "2026B-017 2026B-022 2026B-031 2026B-040 2026B-044 OUTREACH");
	CHECK_TEXT(list->model()->index(4, 0).data(SchedulerProjectList::TimeRole).toString(), "9h55 left");
	// one is picked
	QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualRect(list->model()->index(4, 0)).center());
	CHECK_TEXT(shown(), "");
	CHECK_TEXT(field.project(), "2026B-044");
	CHECK(!field.isUnknown());

	// the text is searched in the ID and the title, in any case
	type("GAL");
	CHECK_TEXT(shown(), "2026B-017 2026B-040");
	CHECK(list->width() == width, "%d, not %d", list->width(), width);
	CHECK(!field.isUnknown(), "not while a project is picked");
	QTest::keyClick(list, Qt::Key_Down);
	QTest::keyClick(list, Qt::Key_Return);
	CHECK_TEXT(field.project(), "2026B-017");
	type("b-04");
	CHECK_TEXT(shown(), "2026B-040 2026B-044");
	QTest::keyClick(list, Qt::Key_Escape);
	CHECK_TEXT(shown(), "");
	CHECK_TEXT(field.project(), "b-04");
	CHECK(field.isUnknown());
	type("NOVAE");
	CHECK_TEXT(shown(), "");
	CHECK(field.isUnknown());
	// the agent ignores the case, the text stays as it was written
	field.setProject(" 2026b-031 ");
	CHECK(!field.isUnknown());
	field.clearFocus();
	CHECK_TEXT(field.project(), "2026b-031");
	field.setProject("");
	CHECK(!field.isUnknown());

	// a project that is added is known, one that is deleted is not
	field.setProject("NOVAE");
	accounting.addProject("Novae", "");
	accounting.flush();
	CHECK(!field.isUnknown());
	accounting.deleteProject("Novae");
	accounting.flush();
	CHECK(field.isUnknown());
	CHECK_TEXT(field.project(), "NOVAE");
	// with the accounting off any project is good, the list has no times
	CHECK(field.isRequired());
	accounting.setEnabled(false);
	accounting.flush();
	CHECK(!field.isUnknown() && !field.isRequired());
	field.showPopup();
	CHECK_TEXT(shown(), "2026B-017 2026B-022 2026B-031 2026B-040 2026B-044 OUTREACH");
	CHECK_TEXT(list->model()->index(0, 0).data(SchedulerProjectList::TimeRole).toString(), "");
	list->hide();
	// the agent goes away
	accounting.clear();
	accounting.flush();
	field.showPopup();
	CHECK_TEXT(shown(), "");
	CHECK_TEXT(field.project(), "NOVAE");
}

static QList<QColor> painted(const SchedulerUsage& usage) {
	QImage image(100, 10, QImage::Format_RGB32);
	image.fill(Qt::black);
	QPainter painter(&image);
	usage.paint(&painter, QRectF(0, 0, 100, 10));
	painter.end();
	QList<QColor> colors;
	for (int x : { 10, 55, 90 }) colors.append(image.pixelColor(x, 5));
	return colors;
}

void testUsage() {
	SchedulerUsage usage;
	CHECK(!usage.isExhausted() && usage.usedPart() == 0 && usage.plannedPart() == 0);
	usage.allocated = true;
	usage.total = 100;
	usage.used = 50;
	usage.planned = 10;
	CHECK(qAbs(usage.usedPart() - 0.5) < 1e-9 && qAbs(usage.plannedPart() - 0.1) < 1e-9);
	CHECK(painted(usage) == QList<QColor>({ SchedulerUsage::usedColor(), SchedulerUsage::plannedColor(), SchedulerUsage::leftColor() }));
	// more planned than left stays in the bar
	usage.planned = 500;
	CHECK(qAbs(usage.usedPart() + usage.plannedPart() - 1) < 1e-9);
	CHECK(painted(usage)[2] == SchedulerUsage::plannedColor());
	// red only with nothing left
	usage.planned = 0;
	usage.used = 99;
	CHECK(!usage.isExhausted() && painted(usage)[0] == SchedulerUsage::usedColor());
	for (int used : { 100, 130 }) {
		usage.used = used;
		CHECK(usage.isExhausted() && painted(usage) == QList<QColor>({ SchedulerUsage::exhaustedColor(), SchedulerUsage::exhaustedColor(), SchedulerUsage::exhaustedColor() }), "used %d", used);
	}
	// no hours at all: nothing can be used
	usage.total = usage.used = 0;
	CHECK(usage.isExhausted() && usage.usedPart() == 1);
}

void testValueTile() {
	SchedulerValueTile tile("Tile");
	tile.setTitle("Used", "of 12h00");
	tile.setValue("12h45");
	tile.show();
	CHECK_TEXT(child<QLabel>(&tile, "TileTitle")->text(), "Used");
	CHECK_TEXT(child<QLabel>(&tile, "TileNote")->text(), "of 12h00");
	QLabel *value = child<QLabel>(&tile, "TileValue"), *before = child<QLabel>(&tile, "TileBefore");
	CHECK(value->text() == "12h45" && before->text().isEmpty());
	CHECK(value->font().bold() && value->font().pointSizeF() > before->font().pointSizeF());
	const int height = tile.sizeHint().height();
	tile.setValue("11h15", "12h45");
	CHECK(value->text() == "11h15" && before->text() == "now 12h45");
	// typing a time does not move the dialog
	CHECK(tile.sizeHint().height() == height, "%d, not %d", tile.sizeHint().height(), height);
	// the longest times are not cut in half of the narrowest dialog
	tile.setTitle("Used", "of 100000h00");
	tile.setValue("-100000h00", "100000h00");
	settle();
	CHECK(tile.sizeHint().width() < 300 && value->width() >= value->sizeHint().width(), "%d", tile.sizeHint().width());
	// a wrong change is red, the next value is not
	auto color = [](QLabel *label) { return label->palette().color(QPalette::WindowText).name(); };
	tile.setWrong("12h45", "7h15 too much");
	CHECK(value->text() == "12h45" && before->text() == "7h15 too much");
	CHECK(color(value) == "#e64545" && color(before) == "#e64545", "%s", color(value).toUtf8().constData());
	tile.setFaded("0h45");
	CHECK(color(value) == "#8c8c8c" && before->text().isEmpty());
	tile.setValue("11h15", "12h45");
	CHECK(color(value) == "#f0f0f0" && color(before) == "#8c8c8c");
	// no note and nothing before
	tile.setTitle("Left");
	tile.setValue("0h45");
	CHECK(child<QLabel>(&tile, "TileNote")->text().isEmpty() && before->text().isEmpty());
}

/* a table of names and numbers, the numbers are fields */
class NumbersModel : public SchedulerTableModel {
public:
	QList<QPair<QString, int>> rows;
	bool has_total = true;
	int measured = 0;

	int rowCount(const QModelIndex& parent = QModelIndex()) const override { return parent.isValid() ? 0 : rows.size() + (has_total ? 1 : 0); }
	int columnCount(const QModelIndex& = QModelIndex()) const override { return 2; }
	int totalRow() const override { return has_total ? rows.size() : -1; }
	QString key(int row) const override { return rows.value(row).first; }
	int rowOf(const QString& key) const override {
		for (int i = 0; i < rows.size(); i++) if (rows[i].first == key) return i;
		return -1;
	}
	bool matches(int row, const QString& filter) const override { return rows[row].first.contains(filter); }
	QVariant headerData(int section, Qt::Orientation, int role) const override {
		return role == Qt::DisplayRole ? QVariant(section ? "Number\nof it" : "Name") : QVariant();
	}
	QVariant data(const QModelIndex& index, int role) const override {
		bool total = index.row() == totalRow();
		if (role == FieldRole) return index.column() == 1 && !total;
		if (role == SortRole && index.column() == 1) return total ? 0 : rows[index.row()].second;
		if (role != Qt::DisplayRole && role != Qt::EditRole) return QVariant();
		if (total) return index.column() ? "sum" : "Total";
		return index.column() ? QString::number(rows[index.row()].second) : rows[index.row()].first;
	}
	Qt::ItemFlags flags(const QModelIndex& index) const override {
		if (index.row() == totalRow()) return Qt::ItemIsEnabled;
		return Qt::ItemIsEnabled | Qt::ItemIsSelectable | (index.column() == 1 ? Qt::ItemIsEditable : Qt::NoItemFlags);
	}
	bool setData(const QModelIndex& index, const QVariant& value, int) override {
		rows[index.row()].second = value.toInt();
		emit dataChanged(index, index);
		return true;
	}
	void reset(const QList<QPair<QString, int>>& others) { beginResetModel(); rows = others; endResetModel(); }
	void removeRow1(int row) { beginRemoveRows(QModelIndex(), row, row); rows.removeAt(row); endRemoveRows(); }
	void append(const QString& name, int number) { beginInsertRows(QModelIndex(), rows.size(), rows.size()); rows.append({ name, number }); endInsertRows(); }
	void changed(int row) { emit dataChanged(index(row, 0), index(row, 1)); }
};

static QString lastShown(SchedulerTable& table) {
	return table.model()->index(table.model()->rowCount() - 1, 0).data().toString();
}

void testTable() {
	NumbersModel model;
	model.rows = { { "b", 9 }, { "a", 10 }, { "c", 100 }, { "ab", 9 } };
	SchedulerTable table(&model);
	table.resize(400, 300);
	table.show();
	settle();

	// the order: by the first column at first, numbers as numbers, the total last in both orders
	CHECK_TEXT(table.shownKeys().join(" "), "a ab b c");
	CHECK_TEXT(lastShown(table), "Total");
	QHeaderView *header = table.horizontalHeader();
	auto click = [&](int column) { QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(header->sectionViewportPosition(column) + 10, header->height() / 2)); };
	click(1);
	CHECK_TEXT(table.shownKeys().join(" "), "b ab a c");
	CHECK_TEXT(lastShown(table), "Total");
	click(1);
	CHECK_TEXT(table.shownKeys().join(" "), "c a b ab");
	CHECK_TEXT(lastShown(table), "Total");
	click(0);
	click(0);
	CHECK_TEXT(table.shownKeys().join(" "), "c b ab a");
	CHECK_TEXT(lastShown(table), "Total");
	click(0);
	// a title of two lines has a higher header
	CHECK(header->height() >= 2 * table.fontMetrics().height(), "%d", header->height());

	// the selection
	QSignalSpy selected(&table, &SchedulerTable::keySelected);
	auto clickRow = [&](int row) { QTest::mouseClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, table.visualRect(table.model()->index(row, 0)).center()); };
	clickRow(1);
	CHECK_TEXT(table.selectedKey(), "ab");
	CHECK(selected.size() == 1);
	// it stays with other values, with other rows and after a reset
	model.changed(3);
	model.append("aa", 1);
	settle();
	CHECK_TEXT(table.selectedKey(), "ab");
	model.reset({ { "z", 1 }, { "ab", 2 }, { "y", 3 } });
	settle();
	CHECK_TEXT(table.selectedKey(), "ab");
	CHECK(table.currentIndex().row() == 0 && table.selectionModel()->isRowSelected(0, QModelIndex()));
	CHECK(selected.size() == 1, "%d", selected.size());
	// it goes with its row
	model.removeRow1(1);
	settle();
	CHECK_TEXT(table.selectedKey(), "");
	CHECK(selected.size() == 2 && selected.last()[0].toString().isEmpty());
	model.reset({ { "b", 9 }, { "a", 10 }, { "c", 100 }, { "ab", 9 } });
	table.selectKey("b");
	QTest::keyClick(&table, Qt::Key_Escape);
	CHECK_TEXT(table.selectedKey(), "");
	table.selectKey("b");
	QTest::mouseClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(50, 280));
	CHECK_TEXT(table.selectedKey(), "");
	table.selectKey("no such row");
	CHECK_TEXT(table.selectedKey(), "");
	// the total can not be selected
	clickRow(4);
	CHECK_TEXT(table.selectedKey(), "");

	// the filter, the selected row that it hides is no longer selected
	table.selectKey("c");
	table.setFilter(" a ");
	settle();
	CHECK_TEXT(table.shownKeys().join(" "), "a ab");
	CHECK_TEXT(lastShown(table), "Total");
	CHECK_TEXT(table.selectedKey(), "");
	table.setFilter("");
	CHECK(table.shownKeys().size() == 4);

	// editing
	CHECK(!table.editField("a", 0));
	CHECK(!table.editField("no such row", 1));
	CHECK(typeIn(&table, "a", 1, "77"));
	CHECK(model.rows[1].second == 77, "%d", model.rows[1].second);
	// a value of the agent does not take away what is typed
	CHECK(table.editField("a", 1));
	QLineEdit *edit = child<QLineEdit>(&table, "SchedulerTableEditor");
	CHECK_TEXT(edit->text(), "77");
	QTest::keyClicks(edit, "5");
	model.rows[1].second = 78;
	model.changed(1);
	CHECK_TEXT(edit->text(), "5");
	QTest::keyClick(edit, Qt::Key_Escape);
	settle();
	CHECK(model.rows[1].second == 78);
	// an editor left without a change sends nothing
	CHECK(table.editField("a", 1));
	edit = child<QLineEdit>(&table, "SchedulerTableEditor");
	model.rows[1].second = 79;
	QTest::keyClick(edit, Qt::Key_Return);
	settle();
	CHECK(model.rows[1].second == 79);

	// a double click and Enter on a row, not on a field
	QSignalSpy activated(&table, &SchedulerTable::keyActivated);
	table.selectKey("ab");
	QTest::keyClick(&table, Qt::Key_Return);
	clickRow(1);
	QTest::mouseDClick(table.viewport(), Qt::LeftButton, Qt::NoModifier, table.visualRect(table.model()->index(1, 0)).center());
	CHECK(activated.size() == 2 && activated.last()[0].toString() == "ab", "%d", activated.size());

	// the columns fill the width and the stretched one keeps its least
	table.setStretchColumn(0);
	CHECK(header->length() == table.viewport()->width(), "%d of %d", header->length(), table.viewport()->width());
	table.resize(150, 300);
	settle();
	CHECK(header->sectionSize(0) == SchedulerTable::MIN_STRETCH_WIDTH, "%d", header->sectionSize(0));
}

static QString plain(QLabel *label) {
	return QTextDocumentFragment::fromHtml(label->text()).toPlainText().remove(QChar(0xFFFC)).simplified();
}

void testStrip() {
	FakeAgent agent;
	SchedulerAccounting accounting;
	agent.define = [&](const SchedulerProperty& property) { accounting.update(property); };
	SchedulerSemesterStrip strip(&accounting);
	strip.show();
	QLabel *name = child<QLabel>(&strip, "SchedulerSemester"), *left = child<QLabel>(&strip, "SchedulerSemesterLeft"), *next = child<QLabel>(&strip, "SchedulerSemesterNext");
	QProgressBar *passed = child<QProgressBar>(&strip, "SchedulerSemesterPassed");
	CHECK_TEXT(plain(name), "No current semester");
	CHECK_TEXT(plain(next), "Add a semester in Semesters");

	agent.fill();
	agent.defineAll();
	settle(150);
	CHECK(plain(name).startsWith("Semester 2026B ") && plain(name).endsWith("UTC"), "%s", plain(name).toUtf8().constData());
	CHECK(name->text().contains("led-green"));
	CHECK(plain(left).endsWith("h left"), "%s", plain(left).toUtf8().constData());
	CHECK(passed->value() == 82, "%d", passed->value());
	CHECK_TEXT(passed->text(), "82% of the semester passed");
	CHECK(plain(next).startsWith("Next 2027A from ") && plain(next).endsWith("hours given to 5 projects"), "%s", plain(next).toUtf8().constData());

	// off: a grey light
	agent.enabled = false;
	agent.defineAccounting();
	settle(150);
	CHECK(name->text().contains("led-grey"));
	// an open semester
	agent.enabled = true;
	agent.semesters = { { "2026B", agent.semesters[1].start, 0 } };
	accounting.clear();
	agent.defineAll();
	settle(150);
	CHECK(plain(name).endsWith("open"), "%s", plain(name).toUtf8().constData());
	CHECK_TEXT(plain(left), "");
	CHECK_TEXT(passed->text(), "The semester has no end");
	CHECK_TEXT(plain(next), "No next semester");
	// none is current: no task starts, a red light
	agent.semesters[0].end = agent.semesters[0].start + 10;
	agent.defineAll();
	settle(150);
	CHECK(name->text().contains("led-red"));
	CHECK_TEXT(plain(name), "No current semester");
}
