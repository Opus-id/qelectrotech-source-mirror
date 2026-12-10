/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "pidfamilies.h"

#include <QSettings>
#include <QVariantMap>

namespace {
	QString rootKey() { return QStringLiteral("pidfamilies/root"); }
	QString lastKey() { return QStringLiteral("pidfamilies/last"); }
	QString hiddenKey() { return QStringLiteral("pidfamilies/hidden"); }
}

PidFamilies &PidFamilies::instance()
{
	static PidFamilies families;
	return families;
}

QString PidFamilies::root()
{
	return QSettings().value(rootKey()).toString();
}

void PidFamilies::setRoot(const QString &path)
{
	if (path == root())
		return;
	QSettings settings;
	if (path.isEmpty())
		settings.remove(rootKey());
	else
		settings.setValue(rootKey(), path);
	emit rootChanged();
}

QString PidFamilies::familyOf(const QString &element_path, const QString &root)
{
	if (root.isEmpty())
		return QString();
		//"custom://" for the root of a collection, "custom://pid" otherwise
	const QString prefix = root.endsWith(QLatin1Char('/')) ? root : root + QLatin1Char('/');
	if (!element_path.startsWith(prefix))
		return QString();
	const QString rest = element_path.mid(prefix.size());
	const int slash = rest.indexOf(QLatin1Char('/'));
	if (slash <= 0)
		return QString();
	return prefix + rest.left(slash);
}

QString PidFamilies::lastPlaced(const QString &family)
{
	return QSettings().value(lastKey()).toMap().value(family).toString();
}

void PidFamilies::remember(const QString &element_path)
{
	const QString family = familyOf(element_path, root());
	if (family.isEmpty())
		return;
	QSettings settings;
	QVariantMap last = settings.value(lastKey()).toMap();
	if (last.value(family).toString() == element_path)
		return;
	last.insert(family, element_path);
	settings.setValue(lastKey(), last);
	emit lastPlacedChanged(family);
}

QStringList PidFamilies::hidden()
{
	return QSettings().value(hiddenKey()).toStringList();
}

bool PidFamilies::isHidden(const QString &family)
{
	return !family.isEmpty() && hidden().contains(family);
}

void PidFamilies::setHidden(const QStringList &families)
{
	QStringList kept;
	for (const QString &family : families)
		if (!family.isEmpty() && !kept.contains(family))
			kept << family;
	kept.sort();
	QStringList before = hidden();
	before.sort();
	if (kept == before)
		return;
	QSettings settings;
	if (kept.isEmpty())
		settings.remove(hiddenKey());
	else
		settings.setValue(hiddenKey(), kept);
	emit hiddenChanged();
}

void PidFamilies::hide(const QString &family)
{
	setHidden(hidden() << family);
}
