/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech. If not, see <http://www.gnu.org/licenses/>.
*/
#include "mainwindowstate.h"

#include <QEvent>
#include <QMainWindow>
#include <QTimer>

namespace {

	/**
		Watches the window, maximized when its state was restored, while it
		may still grow to its maximized size, and applies the saved state
		again after each growth. Goes away once the window has kept its size
		for a few seconds: the layout then belongs to the user.
	*/
class StartupStateKeeper : public QObject
{
	public:
		StartupStateKeeper(QMainWindow *window, const QByteArray &state) :
			QObject(window),
			m_window(window),
			m_state(state),
			m_size(window->size())
		{
			m_quiet.setSingleShot(true);
			m_quiet.setInterval(5000);
			connect(&m_quiet, &QTimer::timeout, this, &QObject::deleteLater);
			m_quiet.start();
			window->installEventFilter(this);
		}

		bool eventFilter(QObject *watched, QEvent *event) override
		{
			if (watched != m_window || event->type() != QEvent::Resize)
				return false;
			m_quiet.start();
			const QSize now = m_window->size();
			if (now.width() > m_size.width() || now.height() > m_size.height()) {
				m_size = now;
					// After the event, once the layout has the new size
				QTimer::singleShot(0, this, [this]() { m_window->restoreState(m_state); });
			}
			return false;
		}

	private:
		QMainWindow *m_window;
		QByteArray m_state;
		QSize m_size;
		QTimer m_quiet;
};

}

/**
	@brief MainWindowState::restore
	Restore the state of the docks and toolbars of window, which must be shown.
	@param window
	@param state : as given by QMainWindow::saveState()
	@return false if the state could not be restored
*/
bool MainWindowState::restore(QMainWindow *window, const QByteArray &state)
{
	if (!window->restoreState(state))
		return false;
	if (window->isMaximized())
		new StartupStateKeeper(window, state);
	return true;
}
