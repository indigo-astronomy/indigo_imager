// SelectedAgent: the workers of ain_imager read the agent chosen in a combo box of a tab from a copy, the combo box
// is read only in the main thread.

#include <stdio.h>
#include <string.h>
#include <atomic>
#include <thread>
#include <vector>
#include <QApplication>
#include <QComboBox>
#include "selectedagent.h"

extern QStringList stub_errors;

static int passed = 0;
static int failed = 0;

static void check(bool ok, const char *what) {
	if (ok) {
		passed++;
	} else {
		failed++;
		printf("FAIL  %s\n", what);
	}
}

static QByteArray read_in_worker(SelectedAgent &agent, QComboBox *combo, bool *ok = nullptr) {
	char name[INDIGO_NAME_SIZE];
	memset(name, 'x', sizeof(name));
	bool result = false;
	std::thread worker([&]() { result = agent.get(combo, name); });
	worker.join();
	if (ok) *ok = result;
	return result ? QByteArray(name) : QByteArray();
}

static QByteArray read_in_main(SelectedAgent &agent, QComboBox *combo) {
	char name[INDIGO_NAME_SIZE];
	return agent.get(combo, name) ? QByteArray(name) : QByteArray();
}

int main(int argc, char **argv) {
	// no display is needed
	if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);
	QComboBox combo;
	SelectedAgent agent;
	char name[INDIGO_NAME_SIZE];

	check(!agent.get(nullptr, name), "no combo box, no agent");
	check(!agent.get(&combo, nullptr), "no buffer, no agent");
	bool ok = false;
	check(read_in_worker(agent, &combo, &ok).isEmpty() && ok, "an empty combo box is no agent, also in a worker");

	// the data of an item is the name of the agent, its text is what the user sees
	combo.addItem("Imager Agent @ a", "Imager Agent @ a");
	combo.addItem("Imager Agent @ b", "Imager Agent @ b");
	check(read_in_main(agent, &combo) == "Imager Agent @ a", "the main thread reads the choice of the combo box");
	check(read_in_worker(agent, &combo) == "Imager Agent @ a", "a worker reads the same choice");

	// a worker reads the copy the main thread made: the choice changed without a read of the main thread is not seen
	combo.setCurrentIndex(1);
	check(read_in_worker(agent, &combo) == "Imager Agent @ a", "a worker does not read the combo box itself");
	check(read_in_main(agent, &combo) == "Imager Agent @ b", "the main thread reads the new choice");
	check(read_in_worker(agent, &combo) == "Imager Agent @ b", "and a worker reads it after it");

	// the slot of a change of the choice reads it in the main thread, as the slots of the agent combo boxes do
	QObject::connect(&combo, QOverload<int>::of(&QComboBox::currentIndexChanged), [&]() {
		char selected[INDIGO_NAME_SIZE];
		agent.get(&combo, selected);
	});
	combo.setCurrentIndex(0);
	check(read_in_worker(agent, &combo) == "Imager Agent @ a", "a change of the choice reaches a worker through its slot");
	combo.removeItem(0);
	check(read_in_worker(agent, &combo) == "Imager Agent @ b", "a removed choice too");
	combo.clear();
	check(read_in_worker(agent, &combo).isEmpty(), "and a cleared combo box");

	// a name longer than a buffer of INDIGO is cut, with the terminating zero
	QString longer(200, QChar('n'));
	combo.addItem(longer, longer);
	check(read_in_main(agent, &combo) == QByteArray(INDIGO_NAME_SIZE - 1, 'n'), "a long name is cut to the size of a name of INDIGO");
	check(read_in_worker(agent, &combo).size() == INDIGO_NAME_SIZE - 1, "also in a worker");
	combo.clear();

	// workers read while the main thread changes the choice: each reads one whole name the combo box had
	QStringList names;
	for (int i = 0; i < 8; i++) {
		QString agent_name = QString("Imager Agent @ server%1").arg(i);
		names << agent_name;
		combo.addItem(agent_name, agent_name);
	}
	std::atomic<bool> stop(false);
	std::atomic<int> reads(0);
	std::atomic<int> torn(0);
	std::vector<std::thread> workers;
	for (int w = 0; w < 4; w++) {
		workers.emplace_back([&]() {
			char selected[INDIGO_NAME_SIZE];
			while (!stop) {
				agent.get(&combo, selected);
				if (!names.contains(QString(selected))) torn++;
				reads++;
			}
		});
	}
	for (int i = 0; i < 20000; i++) {
		combo.setCurrentIndex(i % 8);
	}
	while (reads < 1000) std::this_thread::yield();
	stop = true;
	for (std::thread &worker : workers) worker.join();
	check(torn == 0, "a worker reads a whole name while the choice changes");
	check(reads >= 1000, "the workers read many times");

	// who asked to be told gets each new choice once, before the slots connected after follow() and the read of a worker
	{
		QComboBox followed;
		SelectedAgent choice;
		QList<QByteArray> told;
		choice.follow(&followed, [&](const QByteArray &selected) { told << selected; });
		check(told.isEmpty(), "nothing is told of an empty combo box");
		int late = 0;
		QObject::connect(&followed, QOverload<int>::of(&QComboBox::currentIndexChanged), [&]() {
			if (told.isEmpty() || told.last() != followed.currentData().toString().toUtf8()) late++;
		});
		followed.addItem("a", "Imager Agent @ a");
		followed.addItem("b", "Imager Agent @ b");
		check(told == QList<QByteArray>({ "Imager Agent @ a" }), "the first agent is told, the second is not chosen");
		read_in_main(choice, &followed);
		check(told.size() == 1, "a read of the same choice tells nothing");
		followed.setCurrentIndex(1);
		check(told.last() == "Imager Agent @ b", "a new choice is told");
		followed.removeItem(1);
		check(told.last() == "Imager Agent @ a", "the choice left after a removed one too");
		followed.clear();
		check(told.last().isEmpty() && told.size() == 4, "and that there is no agent any more");
		check(late == 0, "the slots connected later find it told");
	}

	bool outside = false;
	for (const QString &error : stub_errors) outside |= error.contains("outside the main thread");
	check(!outside, "nothing is logged as done outside the main thread");

	printf("%d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
