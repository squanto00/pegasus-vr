// Pegasus Frontend
// Copyright (C) 2017-2018  Mátyás Mustoha
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.


#include "Providers.h"

#include "AppSettings.h"
#include "providers/Provider.h"

#include <algorithm>
#include <memory>

#ifdef Q_OS_ANDROID
#include <QtAndroidExtras/QAndroidJniEnvironment>
#include <QtAndroidExtras/QAndroidJniObject>
#endif


namespace model {
ProviderEntry::ProviderEntry(const size_t idx)
    : m_idx(idx)
{}

bool ProviderEntry::enabled() const {
    return AppSettings::providers().at(m_idx)->enabled();
}

void ProviderEntry::setEnabled(bool value) {
    AppSettings::providers().at(m_idx)->setEnabled(value);
}

const QString& ProviderEntry::name() const {
    return AppSettings::providers().at(m_idx)->display_name();
}


Providers::Providers(QObject* parent)
    : QAbstractListModel(parent)
    , m_role_names({
        { Roles::Name, QByteArrayLiteral("name") },
        { Roles::Enabled, QByteArrayLiteral("enabled") },
    })
{
    for (size_t i = 0; i < AppSettings::providers().size(); i++) {
        const auto& ptr = AppSettings::providers().at(i);
        if ((ptr->flags() & providers::PROVIDER_FLAG_INTERNAL) == 0)
            m_providers.emplace_back(i);
    }
}

QVariantList Providers::androidApps() const
{
    QVariantList result;
#ifdef Q_OS_ANDROID
    constexpr auto JNI_CLASS = "org/pegasus_frontend/android/MainActivity";
    constexpr auto APPLIST_SIGNATURE = "()[Lorg/pegasus_frontend/android/App;";
    QAndroidJniEnvironment env;
    const auto raw = QAndroidJniObject::callStaticObjectMethod(
        JNI_CLASS, "appList", APPLIST_SIGNATURE);
    const auto apps = raw.object<jobjectArray>();
    if (apps == nullptr)
        return result;

    const jsize count = env->GetArrayLength(apps);
    const auto provider_it = std::find_if(
        AppSettings::providers().begin(), AppSettings::providers().end(),
        [](const std::unique_ptr<providers::Provider>& provider) {
            return provider->codename() == QLatin1String("androidapps");
        });
    HashMap<QString, QString> overrides;
    if (provider_it != AppSettings::providers().end()) {
        const auto option_it = (*provider_it)->options().find(QStringLiteral("classification"));
        if (option_it != (*provider_it)->options().cend()) {
            for (const QString& entry : option_it->second) {
                const int separator = entry.lastIndexOf('=');
                if (separator <= 0 || separator == entry.size() - 1)
                    continue;
                overrides[entry.left(separator)] = entry.mid(separator + 1).toLower();
            }
        }
    }

    for (jsize i = 0; i < count; ++i) {
        const QAndroidJniObject app(env->GetObjectArrayElement(apps, i));
        const QString packageName = app.callObjectMethod<jstring>("packageName").toString();
        const QString name = app.callObjectMethod<jstring>("appName").toString();
        const bool automaticVr = app.callMethod<jboolean>("isVr");
        const auto override_it = overrides.find(packageName);
        const QString classification = override_it == overrides.cend()
            ? (automaticVr ? QStringLiteral("auto-vr") : QStringLiteral("auto-android"))
            : override_it->second;
        result.append(QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("packageName"), packageName},
            {QStringLiteral("classification"), classification},
            {QStringLiteral("automaticVr"), automaticVr}
        });
    }
#endif
    return result;
}

void Providers::setAndroidAppClassification(
    const QString& packageName, const QString& classification)
{
#ifdef Q_OS_ANDROID
    if (packageName.isEmpty()
        || (classification != QLatin1String("auto")
            && classification != QLatin1String("android")
            && classification != QLatin1String("vr")))
        return;

    const auto provider_it = std::find_if(
        AppSettings::providers().begin(), AppSettings::providers().end(),
        [](const std::unique_ptr<providers::Provider>& provider) {
            return provider->codename() == QLatin1String("androidapps");
        });
    if (provider_it == AppSettings::providers().end())
        return;

    std::vector<QString> entries;
    const auto option_it = (*provider_it)->options().find(QStringLiteral("classification"));
    if (option_it != (*provider_it)->options().cend()) {
        for (const QString& entry : option_it->second) {
            if (!entry.startsWith(packageName + QLatin1Char('=')))
                entries.push_back(entry);
        }
    }

    if (classification != QLatin1String("auto"))
        entries.push_back(packageName + QLatin1Char('=') + classification);

    (*provider_it)->clearOption(QStringLiteral("classification"));
    if (!entries.empty())
        (*provider_it)->setOption(QStringLiteral("classification"), std::move(entries));
    AppSettings::save_config();
#endif
}

int Providers::count() const
{
    return static_cast<int>(m_providers.size());
}

int Providers::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid())
        return 0;

    return count();
}

QVariant Providers::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || rowCount() <= index.row())
        return {};

    const auto& provider = m_providers.at(static_cast<size_t>(index.row()));
    switch (role) {
        case Roles::Name:
            return provider.name();
        case Roles::Enabled:
            return provider.enabled();
        default:
            return {};
    }
}

bool Providers::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (data(index, role) == value)
        return false;

    auto& provider = m_providers.at(static_cast<size_t>(index.row()));
    switch (role) {
        case Roles::Enabled:
            provider.setEnabled(value.toBool());
            break;
        default:
            return false;
    }

    emit dataChanged(index, index, QVector<int>() << role);
    AppSettings::save_config();
    return true;
}

Qt::ItemFlags Providers::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;

    return Qt::ItemIsEditable | Qt::ItemNeverHasChildren | QAbstractListModel::flags(index);
}
} // namespace model
