// Pegasus Frontend
// Copyright (C) 2017-2020  Mátyás Mustoha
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


#include "AndroidAppsProvider.h"

#include "Log.h"
#include "model/gaming/Assets.h"
#include "model/gaming/Collection.h"
#include "model/gaming/Game.h"
#include "providers/SearchContext.h"
#include "providers/android_apps/AndroidAppsMetadata.h"

#include <QFileInfo>
#include <QtAndroidExtras/QAndroidJniEnvironment>
#include <QtAndroidExtras/QAndroidJniObject>


namespace {
using ClassificationOverrides = HashMap<QString, QString>;

ClassificationOverrides read_classification_overrides(
    const HashMap<QString, std::vector<QString>>& options)
{
    ClassificationOverrides overrides;
    const auto option_it = options.find(QStringLiteral("classification"));
    if (option_it == options.cend())
        return overrides;

    for (const QString& entry : option_it->second) {
        const int separator = entry.lastIndexOf('=');
        if (separator <= 0 || separator == entry.size() - 1)
            continue;

        const QString package = entry.left(separator).trimmed();
        const QString classification = entry.mid(separator + 1).trimmed().toLower();
        if (package.isEmpty())
            continue;

        if (classification == QLatin1String("vr")
            || classification == QLatin1String("android"))
            overrides[package] = classification;
    }

    return overrides;
}


HashMap<QString, model::Game*> find_apps_for(
    model::Collection& apps_collection,
    model::Collection& vr_collection,
    const ClassificationOverrides& overrides,
    providers::SearchContext& sctx)
{
    constexpr auto JNI_CLASS = "org/pegasus_frontend/android/MainActivity";
    constexpr auto APPLIST_METHOD = "appList";
    constexpr auto APPLIST_SIGNATURE = "()[Lorg/pegasus_frontend/android/App;";
    constexpr auto APP_NAME = "appName";
    constexpr auto APP_PACKAGE = "packageName";
    constexpr auto APP_LAUNCH_ACT = "launchAction";
    constexpr auto APP_LAUNCH_CPT = "launchComponent";
    constexpr auto APP_LAUNCH_CAT = "launchCategory";
    constexpr auto APP_IS_VR = "isVr";


    HashMap<QString, model::Game*> app_game_map;

    QAndroidJniEnvironment jni_env;
    const auto jni_applist_raw = QAndroidJniObject::callStaticObjectMethod(JNI_CLASS, APPLIST_METHOD, APPLIST_SIGNATURE);
    const auto jni_applist = jni_applist_raw.object<jobjectArray>();

    const jsize app_count = jni_env->GetArrayLength(jni_applist);
    for (jsize i = 0; i < app_count; i++) {
        const QAndroidJniObject jni_app = jni_env->GetObjectArrayElement(jni_applist, i);

        const QString appname = jni_app.callObjectMethod<jstring>(APP_NAME).toString();
        const QString package = jni_app.callObjectMethod<jstring>(APP_PACKAGE).toString();
        const QString action = jni_app.callObjectMethod<jstring>(APP_LAUNCH_ACT).toString();
        const QString component = jni_app.callObjectMethod<jstring>(APP_LAUNCH_CPT).toString();
        const QString category = jni_app.callObjectMethod<jstring>(APP_LAUNCH_CAT).toString();

        // Oculus category discovery is the automatic signal. User overrides always win.
        bool is_vr = jni_app.callMethod<jboolean>(APP_IS_VR);
        const auto override_it = overrides.find(package);
        if (override_it != overrides.cend())
            is_vr = override_it->second == QLatin1String("vr");

        const QString game_uri = QStringLiteral("android:") + package;
        model::Game* game_ptr = sctx.game_by_uri(game_uri);
        if (!game_ptr) {
            model::Collection& collection = is_vr ? vr_collection : apps_collection;
            game_ptr = sctx.create_game_for(collection);
            sctx.game_add_uri(*game_ptr, game_uri);
        }
        app_game_map.emplace(package, game_ptr);

        const QString icon_uri = QStringLiteral("image://androidicons/") + package;
        (*game_ptr)
            .setTitle(appname)
            .setLaunchCmd(QStringLiteral("am start --user 0 -a %1 -c %2 -n %3").arg(action, category, component))
            .assetsMut()
            .add_uri(AssetType::BOX_FRONT, icon_uri)
            .add_uri(AssetType::UI_TILE, icon_uri);
    }

    return app_game_map;
}


void fill_metadata_from_cache(
    HashMap<QString, model::Game*>& app_game_map,
    const providers::android::MetadataHelper& metahelper)
{
    std::vector<QString> found_apps;
    found_apps.reserve(app_game_map.size());

    // TODO: C++17
    for (const auto& entry : app_game_map) {
        const QString& app = entry.first;
        model::Game& game = *entry.second;

        const bool found = metahelper.fill_from_cache(app, game);
        if (found)
            found_apps.emplace_back(app);
    }

    for (const QString& app : found_apps)
        app_game_map.erase(app);
}

void fill_metadata_from_network(
    HashMap<QString, model::Game*>& app_game_map,
    const providers::android::MetadataHelper& metahelper,
    providers::SearchContext& sctx)
{
    if (app_game_map.empty())
        return;

    if (!sctx.has_network())
        return;

    // TODO: C++17
    for (const auto& entry : app_game_map) {
        const QString& app = entry.first;
        model::Game* const game = entry.second;
        metahelper.fill_from_network(app, *game, sctx);
    }
}
} // namespace


namespace providers {
namespace android {

AndroidAppsProvider::AndroidAppsProvider(QObject* parent)
    : Provider(QLatin1String("androidapps"), QStringLiteral("Quest Apps"), PROVIDER_FLAG_CACHEABLE, parent)
    , m_metahelper(display_name())
{}

Provider& AndroidAppsProvider::run(SearchContext& sctx)
{
    const QString APPS_TAG(QStringLiteral("Applications"));
    const QString VR_TAG(QStringLiteral("VR Games"));

    model::Collection& apps_collection = *sctx.get_or_create_collection(APPS_TAG);
    apps_collection.setShortName(APPS_TAG);

    model::Collection& vr_collection = *sctx.get_or_create_collection(VR_TAG);
    vr_collection.setShortName(VR_TAG);

    const ClassificationOverrides overrides = read_classification_overrides(options());
    HashMap<QString, model::Game*> app_game_map =
        find_apps_for(apps_collection, vr_collection, overrides, sctx);
    Log::info(display_name(), LOGMSG("%1 apps found").arg(app_game_map.size()));
    if (app_game_map.empty())
        return *this;

    fill_metadata_from_cache(app_game_map, m_metahelper);
    fill_metadata_from_network(app_game_map, m_metahelper, sctx);
    return *this;
}

} // namespace android
} // namespace providers
