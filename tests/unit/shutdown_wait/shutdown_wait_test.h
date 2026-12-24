#ifndef SHUTDOWN_WAIT_TEST_H
#define SHUTDOWN_WAIT_TEST_H

#include <atomic>
#include <QObject>

// as the INDIGO client: its signals reach the window through a blocking connection
class Sender : public QObject {
	Q_OBJECT
signals:
	void changed(int value);
};

// as the window
class Receiver : public QObject {
	Q_OBJECT
public:
	std::atomic<int> calls{0};
public slots:
	void on_changed(int value) {
		(void)value;
		calls++;
	}
};

#endif
