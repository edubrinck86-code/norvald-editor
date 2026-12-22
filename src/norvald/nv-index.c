/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-index.h"
#include "nv-settings.h"

struct _NvIndex
{
  GObject    parent_instance;
  NvNotes   *notes;
  GPtrArray *monitors;
  guint      source;
};

G_DEFINE_FINAL_TYPE (NvIndex, nv_index, G_TYPE_OBJECT)

enum { CHANGED, N_SIGNALS };

static guint signals[N_SIGNALS];

static void on_dir_changed (NvIndex *self);

static void
watch (NvIndex    *self,
       const char *path)
{
  g_autoptr(GFile) file = g_file_new_for_path (path);
  GFileMonitor *monitor = g_file_monitor_directory (file, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);

  if (monitor == NULL)
    return;

  g_signal_connect_swapped (monitor, "changed", G_CALLBACK (on_dir_changed), self);
  g_ptr_array_add (self->monitors, monitor);
}

void
nv_index_refresh (NvIndex *self)
{
  const char *root = nv_settings_notes_dir ();

  g_clear_handle_id (&self->source, g_source_remove);
  g_clear_pointer (&self->notes, nv_notes_free);
  self->notes = nv_notes_scan (root);

  g_ptr_array_set_size (self->monitors, 0);
  watch (self, root);
  for (guint i = 0; i < self->notes->notebooks->len; i++)
    {
      g_autofree char *dir = g_build_filename (root, g_ptr_array_index (self->notes->notebooks, i), NULL);

      watch (self, dir);
    }

  g_signal_emit (self, signals[CHANGED], 0);
}

static gboolean
rescan_cb (gpointer data)
{
  NvIndex *self = data;

  self->source = 0;
  nv_index_refresh (self);

  return G_SOURCE_REMOVE;
}

static void
on_dir_changed (NvIndex *self)
{
  if (self->source == 0)
    self->source = g_timeout_add (250, rescan_cb, self);
}

const NvNotes *
nv_index_notes (NvIndex *self)
{
  return self->notes;
}

static void
monitor_free (gpointer data)
{
  g_file_monitor_cancel (data);
  g_object_unref (data);
}

static void
nv_index_class_init (NvIndexClass *klass)
{
  signals[CHANGED] = g_signal_new ("changed", NV_TYPE_INDEX, G_SIGNAL_RUN_LAST, 0,
                                   NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
nv_index_init (NvIndex *self)
{
  self->monitors = g_ptr_array_new_with_free_func (monitor_free);
}

NvIndex *
nv_index_get (void)
{
  static NvIndex *shared;

  if (shared == NULL)
    {
      shared = g_object_new (NV_TYPE_INDEX, NULL);
      nv_index_refresh (shared);
    }

  return shared;
}
