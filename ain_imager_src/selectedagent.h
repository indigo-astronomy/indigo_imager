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

#ifndef _SELECTEDAGENT_H
#define _SELECTEDAGENT_H

#include <string.h>
#include <QComboBox>
#include <QMutex>
#include <QByteArray>
#include <indigo/indigo_bus.h>
#include "mainthread.h"

// The agent chosen in a combo box of a tab, for the workers too. The combo box is changed and read only in the
// main thread, each read there keeps a copy of the choice, a worker reads the copy. follow() keeps the copy in
// step with every change of the choice, also before the first read.
class SelectedAgent {
public:
	// to be called before the tab connects its own slot to the combo box, the copy is then up to date in that slot
	void follow(QComboBox *combo) {
		auto update = [this, combo]() {
			QByteArray name = combo->currentData().toString().toUtf8();
			QMutexLocker lock(&m_mutex);
			m_name = name;
		};
		QObject::connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), combo, update);
		QObject::connect(combo, &QComboBox::currentTextChanged, combo, update);
		update();
	}

	// the name of the agent, at most INDIGO_NAME_SIZE bytes with the terminating zero
	bool get(QComboBox *combo, char *selected_agent) {
		if (!selected_agent || !combo) return false;
		if (is_main_thread()) {
			QByteArray name = combo->currentData().toString().toUtf8();
			QMutexLocker lock(&m_mutex);
			m_name = name;
		}
		QMutexLocker lock(&m_mutex);
		strncpy(selected_agent, m_name.constData(), INDIGO_NAME_SIZE - 1);
		selected_agent[INDIGO_NAME_SIZE - 1] = '\0';
		return true;
	}

private:
	QMutex m_mutex;
	QByteArray m_name;
};

#endif /* _SELECTEDAGENT_H */
