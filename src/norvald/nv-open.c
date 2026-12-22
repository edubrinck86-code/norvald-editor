/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-logic.h"
#include "nv-open.h"

void
nv_open_uri (GtkWindow  *parent,
             const char *uri)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GdkAppLaunchContext) context = NULL;

  if (!nv_uri_allowed (uri))
    {
      g_message ("Endereço não aberto: esquema não permitido");
      return;
    }

  /* O endereço vai byte a byte, como está na nota. */
  context = gdk_display_get_app_launch_context (gdk_display_get_default ());
  if (!g_app_info_launch_default_for_uri (uri, G_APP_LAUNCH_CONTEXT (context), &error))
    g_warning ("Falha ao abrir o endereço: %s", error->message);
}
