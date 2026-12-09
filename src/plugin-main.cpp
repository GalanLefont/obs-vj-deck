#include "vj-deck-widget.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QMetaObject>
#include <QString>

OBS_DECLARE_MODULE()
OBS_MODULE_AUTHOR("OBS VJ Deck")
OBS_MODULE_USE_DEFAULT_LOCALE("obs-vj-deck", "en-US")

namespace {

constexpr const char *kDockId = "obs_vj_deck";
vjdeck::VJDeckWidget *g_deckWidget = nullptr;

void OnSourceRenamed(void *, calldata_t *cd)
{
	if (!g_deckWidget || !cd)
		return;
	const char *prevName = calldata_string(cd, "prev_name");
	const char *newName = calldata_string(cd, "new_name");
	if (!prevName || !newName)
		return;

	const QString oldQ = QString::fromUtf8(prevName);
	const QString newQ = QString::fromUtf8(newName);
	QMetaObject::invokeMethod(
		g_deckWidget,
		[oldQ, newQ]() {
			if (g_deckWidget)
				g_deckWidget->handleSourceRenamed(oldQ, newQ);
		},
		Qt::QueuedConnection);
}

void OnFrontendEvent(enum obs_frontend_event event, void *)
{
	if (!g_deckWidget)
		return;

	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		QMetaObject::invokeMethod(
			g_deckWidget,
			[]() {
				if (g_deckWidget)
					g_deckWidget->rebuildFromScene();
			},
			Qt::QueuedConnection);
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		QMetaObject::invokeMethod(
			g_deckWidget,
			[]() {
				if (g_deckWidget)
					g_deckWidget->rebuildFromScene();
			},
			Qt::QueuedConnection);
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		g_deckWidget->shutdown();
		break;
	default:
		break;
	}
}

void OnSaveLoad(obs_data_t *saveData, bool saving, void *)
{
	if (!g_deckWidget)
		return;

	if (saving) {
		g_deckWidget->saveToObsData(saveData);
	} else {
		g_deckWidget->loadFromObsData(saveData);
		QMetaObject::invokeMethod(
			g_deckWidget,
			[]() {
				if (g_deckWidget)
					g_deckWidget->rebuildFromScene();
			},
			Qt::QueuedConnection);
	}
}

} // namespace

MODULE_EXPORT const char *obs_module_name(void)
{
	return obs_module_text("VJDeck");
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("VJDeck.Description");
}

bool obs_module_load(void)
{
	blog(LOG_INFO, "[obs-vj-deck] loading plugin");

	g_deckWidget = new vjdeck::VJDeckWidget();
	if (!obs_frontend_add_dock_by_id(kDockId, obs_module_text("VJDeck"), g_deckWidget)) {
		blog(LOG_WARNING, "[obs-vj-deck] failed to register dock");
		delete g_deckWidget;
		g_deckWidget = nullptr;
		return false;
	}

	obs_frontend_add_event_callback(OnFrontendEvent, nullptr);
	obs_frontend_add_save_callback(OnSaveLoad, nullptr);
	signal_handler_connect(obs_get_signal_handler(), "source_rename", OnSourceRenamed, nullptr);

	blog(LOG_INFO, "[obs-vj-deck] loaded successfully");
	return true;
}

void obs_module_unload(void)
{
	signal_handler_disconnect(obs_get_signal_handler(), "source_rename", OnSourceRenamed, nullptr);
	obs_frontend_remove_save_callback(OnSaveLoad, nullptr);
	obs_frontend_remove_event_callback(OnFrontendEvent, nullptr);

	if (g_deckWidget) {
		g_deckWidget->shutdown();
		obs_frontend_remove_dock(kDockId);
		g_deckWidget = nullptr;
	}

	blog(LOG_INFO, "[obs-vj-deck] unloaded");
}
