/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "config.h"

#include "nv-group.h"

static gint
day_number (GDateTime *when)
{
  GDate date;

  g_date_clear (&date, 1);
  g_date_set_dmy (&date, g_date_time_get_day_of_month (when), g_date_time_get_month (when), g_date_time_get_year (when));

  return g_date_get_julian (&date);
}

char *
nv_date_group (GDateTime *then,
               GDateTime *now,
               gboolean   pinned)
{
  static const char *months[] = {
    "Janeiro", "Fevereiro", "Março", "Abril", "Maio", "Junho",
    "Julho", "Agosto", "Setembro", "Outubro", "Novembro", "Dezembro",
  };
  const char *month;
  int days;

  if (pinned)
    return g_strdup ("Fixadas");
  if (then == NULL)
    return g_strdup ("Sem data");

  days = day_number (now) - day_number (then);
  if (days <= 0)
    return g_strdup ("Hoje");
  if (days == 1)
    return g_strdup ("Ontem");
  if (days < 7)
    return g_strdup ("7 dias");

  month = months[g_date_time_get_month (then) - 1];
  if (g_date_time_get_year (then) == g_date_time_get_year (now))
    return g_strdup (month);

  return g_strdup_printf ("%s de %d", month, g_date_time_get_year (then));
}
