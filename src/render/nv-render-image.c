/* Imagem local; a remota não é baixada. SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include <glib/gstdio.h>

#include "nv-render-private.h"

#define MAX_IMAGE_BYTES (30 * 1024 * 1024)
#define MAX_HEIGHT 480

static GtkWidget *
placeholder (const char *alt,
             const char *why)
{
  g_autofree char *text = g_strdup_printf ("🖼 %s\n%s", alt, why);
  GtkWidget *label = gtk_label_new (text);

  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_justify (GTK_LABEL (label), GTK_JUSTIFY_CENTER);
  gtk_widget_add_css_class (label, "nv-imagem-vazia");
  gtk_widget_add_css_class (label, "dim-label");

  return label;
}

GtkWidget *
nv_render_image_new (const nv_md_block *block,
                     GFile             *base_dir)
{
  g_autofree char *scheme = NULL;
  g_autofree char *path = NULL;
  g_autofree char *unescaped = NULL;
  g_autoptr(GFile) file = NULL;
  g_autoptr(GdkTexture) texture = NULL;
  GtkWidget *picture;
  nv_md_block_info info;
  GStatBuf st;
  int width, height;

  nv_md_block_get (block, &info);

  scheme = g_uri_parse_scheme (info.info);
  if (scheme != NULL || g_str_has_prefix (info.info, "//"))
    return placeholder (info.literal, "imagem remota não é baixada");

  unescaped = g_uri_unescape_string (info.info, NULL);
  if (unescaped == NULL || base_dir == NULL)
    return placeholder (info.literal, info.info);

  file = g_file_resolve_relative_path (base_dir, unescaped);
  path = g_file_get_path (file);

  if (path == NULL || g_stat (path, &st) != 0 || !S_ISREG (st.st_mode) || st.st_size > MAX_IMAGE_BYTES)
    return placeholder (info.literal, info.info);

  if (!(texture = gdk_texture_new_from_filename (path, NULL)))
    return placeholder (info.literal, info.info);

  width = MAX (gdk_texture_get_width (texture), 1);
  height = MAX (gdk_texture_get_height (texture), 1);
  if (width > NV_MD_MEDIDA_PX)
    {
      height = height * NV_MD_MEDIDA_PX / width;
      width = NV_MD_MEDIDA_PX;
    }

  picture = gtk_picture_new_for_paintable (GDK_PAINTABLE (texture));
  gtk_picture_set_content_fit (GTK_PICTURE (picture), GTK_CONTENT_FIT_SCALE_DOWN);
  gtk_picture_set_alternative_text (GTK_PICTURE (picture), info.literal);
  gtk_widget_set_size_request (picture, -1, MIN (height, MAX_HEIGHT));

  return picture;
}
