/*
 * Copyright (C) 2007-2010 Nick Schermer <nick@xfce.org>
 * Copyright (C) 2012      Guido Berhoerster <gber@opensuse.org>
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 2 of the License, or (at your option)
 * any later version.
 *
 * This library is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#ifdef HAVE_MATH_H
#include <math.h>
#endif

#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <libxfce4ui/libxfce4ui.h>
#include <libxfce4panel/libxfce4panel.h>
#include <common/panel-private.h>
#include <common/panel-xfconf.h>
#include <common/panel-utils.h>

#include "clock.h"
#include "clock-time.h"
#include "clock-analog.h"
#include "clock-binary.h"
#include "clock-digital.h"
#include "clock-fuzzy.h"
#include "clock-lcd.h"
#include "clock-dialog_ui.h"
#include "clock-sleep-monitor.h"

/* TRANSLATORS: adjust this accordingly for your locale format */
#define DEFAULT_TOOLTIP_FORMAT NC_("Date", "%A %d %B %Y")

/* Please adjust the following command to match your distribution */
/* e.g. "time-admin" */
#define DEFAULT_TIME_CONFIG_TOOL "time-admin"

/* Use the posix directory for the names. If people want a time based on posix or
 * right time, they can prepend that manually in the entry */
#define ZONEINFO_DIR "/usr/share/zoneinfo/"



static void     clock_plugin_get_property              (GObject               *object,
                                                        guint                  prop_id,
                                                        GValue                *value,
                                                        GParamSpec            *pspec);
static void     clock_plugin_set_property              (GObject               *object,
                                                        guint                  prop_id,
                                                        const GValue          *value,
                                                        GParamSpec            *pspec);
static gboolean clock_plugin_leave_notify_event        (GtkWidget             *widget,
                                                        GdkEventCrossing      *event,
                                                        ClockPlugin           *plugin);
static gboolean clock_plugin_enter_notify_event        (GtkWidget             *widget,
                                                        GdkEventCrossing      *event,
                                                        ClockPlugin           *plugin);
static gboolean clock_plugin_button_press_event        (GtkWidget             *widget,
                                                        GdkEventButton        *event,
                                                        ClockPlugin           *plugin);
static void     clock_plugin_construct                 (XfcePanelPlugin       *panel_plugin);
static void     clock_plugin_free_data                 (XfcePanelPlugin       *panel_plugin);
static gboolean clock_plugin_size_changed              (XfcePanelPlugin       *panel_plugin,
                                                        gint                   size);
static void     clock_plugin_size_ratio_changed        (XfcePanelPlugin       *panel_plugin);
static void     clock_plugin_mode_changed              (XfcePanelPlugin       *panel_plugin,
                                                        XfcePanelPluginMode    mode);
static void     clock_plugin_screen_position_changed   (XfcePanelPlugin       *panel_plugin,
                                                        XfceScreenPosition     position);
static void     clock_plugin_configure_plugin          (XfcePanelPlugin       *panel_plugin);
static void     clock_plugin_set_mode                  (ClockPlugin           *plugin);
static void     clock_plugin_reposition_calendar       (ClockPlugin           *plugin);
static gboolean clock_plugin_pointer_grab              (ClockPlugin           *plugin,
                                                        GtkWidget             *widget,
                                                        gboolean               keep,
                                                        guint32                activate_time);
static void     clock_plugin_pointer_ungrab            (ClockPlugin           *plugin,
                                                        GtkWidget             *widget);
static gboolean clock_plugin_calendar_pointed          (GtkWidget             *calendar_window,
                                                        gdouble                x_root,
                                                        gdouble                y_root);
static gboolean clock_plugin_calendar_button_press_event (GtkWidget           *calendar_window,
                                                          GdkEventButton      *event,
                                                          ClockPlugin         *plugin);
static gboolean clock_plugin_calendar_key_press_event  (GtkWidget             *calendar_window,
                                                        GdkEventKey           *event,
                                                        ClockPlugin           *plugin);
static void     clock_plugin_popup_calendar            (ClockPlugin           *plugin);
static void     clock_plugin_calendar_stop_timer       (ClockPlugin           *plugin);
static void     clock_plugin_hide_calendar             (ClockPlugin           *plugin);
static gboolean clock_plugin_tooltip                   (gpointer               user_data);



enum
{
  PROP_0,
  PROP_MODE,
  PROP_TOOLTIP_FORMAT,
  PROP_COMMAND,
  PROP_ROTATE_VERTICALLY,
  PROP_TIME_CONFIG_TOOL
};

typedef enum
{
  CLOCK_PLUGIN_MODE_ANALOG = 0,
  CLOCK_PLUGIN_MODE_BINARY,
  CLOCK_PLUGIN_MODE_DIGITAL,
  CLOCK_PLUGIN_MODE_FUZZY,
  CLOCK_PLUGIN_MODE_LCD,

  /* defines */
  CLOCK_PLUGIN_MODE_MIN = CLOCK_PLUGIN_MODE_ANALOG,
  CLOCK_PLUGIN_MODE_MAX = CLOCK_PLUGIN_MODE_LCD,
  CLOCK_PLUGIN_MODE_DEFAULT = CLOCK_PLUGIN_MODE_DIGITAL
}
ClockPluginMode;

struct _ClockPluginClass
{
  XfcePanelPluginClass __parent__;
};

struct _ClockPlugin
{
  XfcePanelPlugin __parent__;

  GtkWidget          *clock;
  GtkWidget          *button;

  GtkWidget          *calendar_window;

  /* windows 11 style flyout */
  GtkWidget          *cal_time_label;
  GtkWidget          *cal_date_label;
  GtkWidget          *cal_month_label;
  GtkWidget          *cal_days;
  GtkWidget          *cal_body;
  GtkWidget          *cal_toggle_image;
  GtkWidget          *cal_stack;
  GtkWidget          *cal_months;
  GtkWidget          *cal_years;
  GtkWidget          *cal_title;
  gint                cal_view; /* 0 = days, 1 = months, 2 = years */
  gboolean            cal_collapsed;
  guint               cal_timeout;
  gint                cal_year;
  gint                cal_month;
  gint                cal_today;
  gint                cal_selected;

  gchar              *command;
  ClockPluginMode     mode;
  guint               rotate_vertically : 1;

  gchar              *tooltip_format;
  ClockTimeTimeout   *tooltip_timeout;

  GdkSeat            *seat;
  gboolean            seat_grabbed;

  gchar              *time_config_tool;
  ClockTime          *time;

  /* may be NULL if no sleep monitor could be instatiated */
  ClockSleepMonitor  *sleep_monitor;
};

typedef struct
{
  ClockPlugin *plugin;
  GtkBuilder  *builder;
  guint        zonecompletion_idle;
}
ClockPluginDialog;

static const gchar *tooltip_formats[] =
{
  DEFAULT_TOOLTIP_FORMAT,
  "%x",
  N_("Week %V"),
  NULL
};

static const gchar *digital_time_formats[] =
{
  DEFAULT_DIGITAL_TIME_FORMAT,
  "%T",
  "%_H:%M",
  "%H:%M",
  "%I:%M %p",
  "%H:%M:%S",
  "%l:%M:%S %P",
  NULL
};

static const gchar *digital_date_formats[] =
{
  DEFAULT_DIGITAL_DATE_FORMAT,
  "%Y %B %d",
  "%m/%d/%Y",
  "%B %d, %Y",
  "%b %d, %Y",
  "%d/%m/%Y",
  "%d %B %Y",
  "%d %b %Y",
  "%A, %B %d, %Y",
  "%a, %b %d, %Y",
  "%A, %d %B %Y",
  "%a, %d %b %Y",
  NULL
};

enum
{
  COLUMN_FORMAT,
  COLUMN_SEPARATOR,
  COLUMN_TEXT,
  N_COLUMNS
};



/* define the plugin */
XFCE_PANEL_DEFINE_PLUGIN (ClockPlugin, clock_plugin,
  clock_time_register_type,
  xfce_clock_analog_register_type,
  xfce_clock_binary_register_type,
  xfce_clock_digital_register_type,
  xfce_clock_fuzzy_register_type,
  xfce_clock_lcd_register_type)



static void
clock_plugin_class_init (ClockPluginClass *klass)
{
  GObjectClass         *gobject_class;
  XfcePanelPluginClass *plugin_class;

  gobject_class = G_OBJECT_CLASS (klass);
  gobject_class->set_property = clock_plugin_set_property;
  gobject_class->get_property = clock_plugin_get_property;

  plugin_class = XFCE_PANEL_PLUGIN_CLASS (klass);
  plugin_class->construct = clock_plugin_construct;
  plugin_class->free_data = clock_plugin_free_data;
  plugin_class->size_changed = clock_plugin_size_changed;
  plugin_class->mode_changed = clock_plugin_mode_changed;
  plugin_class->screen_position_changed = clock_plugin_screen_position_changed;
  plugin_class->configure_plugin = clock_plugin_configure_plugin;

  g_object_class_install_property (gobject_class,
                                   PROP_MODE,
                                   g_param_spec_uint ("mode",
                                                      NULL, NULL,
                                                      CLOCK_PLUGIN_MODE_MIN,
                                                      CLOCK_PLUGIN_MODE_MAX,
                                                      CLOCK_PLUGIN_MODE_DEFAULT,
                                                      G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_TOOLTIP_FORMAT,
                                   g_param_spec_string ("tooltip-format",
                                                        NULL, NULL,
                                                        DEFAULT_TOOLTIP_FORMAT,
                                                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_ROTATE_VERTICALLY,
                                   g_param_spec_boolean ("rotate-vertically",
                                                         NULL, NULL,
                                                         TRUE,
                                                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_COMMAND,
                                   g_param_spec_string ("command",
                                                        NULL, NULL, NULL,
                                                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));

  g_object_class_install_property (gobject_class,
                                   PROP_TIME_CONFIG_TOOL,
                                   g_param_spec_string ("time-config-tool",
                                                        NULL, NULL,
                                                        DEFAULT_TIME_CONFIG_TOOL,
                                                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
}



static void
clock_plugin_init (ClockPlugin *plugin)
{
  plugin->mode = CLOCK_PLUGIN_MODE_DEFAULT;
  plugin->clock = NULL;
  plugin->tooltip_format = g_strdup (DEFAULT_TOOLTIP_FORMAT);
  plugin->tooltip_timeout = NULL;
  plugin->command = g_strdup ("");
  plugin->time_config_tool = g_strdup (DEFAULT_TIME_CONFIG_TOOL);
  plugin->rotate_vertically = TRUE;
  plugin->seat = NULL;
  plugin->seat_grabbed = FALSE;
  plugin->time = clock_time_new ();
  plugin->sleep_monitor = clock_sleep_monitor_create();

  plugin->button = xfce_panel_create_toggle_button ();
  /* xfce_panel_plugin_add_action_widget (XFCE_PANEL_PLUGIN (plugin), plugin->button); */
  gtk_container_add (GTK_CONTAINER (plugin), plugin->button);
  gtk_widget_set_name (plugin->button, "clock-button");
  gtk_button_set_relief (GTK_BUTTON (plugin->button), GTK_RELIEF_NONE);
  /* Have to handle all events in the button object rather than the plugin.
   * Otherwise, default handlers will block the events. */
  g_signal_connect (G_OBJECT (plugin->button), "button-press-event",
                    G_CALLBACK (clock_plugin_button_press_event), plugin);
  g_signal_connect (G_OBJECT (plugin->button), "enter-notify-event",
                    G_CALLBACK (clock_plugin_enter_notify_event), plugin);
  g_signal_connect (G_OBJECT (plugin->button), "leave-notify-event",
                    G_CALLBACK (clock_plugin_leave_notify_event), plugin);
  gtk_widget_show (plugin->button);
}



static void
clock_plugin_get_property (GObject    *object,
                           guint       prop_id,
                           GValue     *value,
                           GParamSpec *pspec)
{
  ClockPlugin *plugin = XFCE_CLOCK_PLUGIN (object);

  switch (prop_id)
    {
    case PROP_MODE:
      g_value_set_uint (value, plugin->mode);
      break;

    case PROP_TOOLTIP_FORMAT:
      g_value_set_string (value, plugin->tooltip_format);
      break;

    case PROP_COMMAND:
      g_value_set_string (value, plugin->command);
      break;

    case PROP_TIME_CONFIG_TOOL:
      g_value_set_string (value, plugin->time_config_tool);
      break;

    case PROP_ROTATE_VERTICALLY:
      g_value_set_boolean (value, plugin->rotate_vertically);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
    }
}



static void
clock_plugin_set_property (GObject      *object,
                           guint         prop_id,
                           const GValue *value,
                           GParamSpec   *pspec)
{
  ClockPlugin *plugin = XFCE_CLOCK_PLUGIN (object);
  gboolean     rotate_vertically;

  switch (prop_id)
    {
    case PROP_MODE:
      if (plugin->mode != g_value_get_uint (value))
        {
          plugin->mode = g_value_get_uint (value);
          clock_plugin_set_mode (plugin);
        }
      break;

    case PROP_TOOLTIP_FORMAT:
      g_free (plugin->tooltip_format);
      plugin->tooltip_format = g_value_dup_string (value);
      break;

    case PROP_COMMAND:
      g_free (plugin->command);
      plugin->command = g_value_dup_string (value);
      /*
       * ensure the calendar window is hidden since a non-empty command disables
       * toggling
       */
      clock_plugin_hide_calendar (plugin);
      break;

    case PROP_TIME_CONFIG_TOOL:
      g_free (plugin->time_config_tool);
      plugin->time_config_tool = g_value_dup_string (value);
      break;

    case PROP_ROTATE_VERTICALLY:
      rotate_vertically = g_value_get_boolean (value);
      if (plugin->rotate_vertically != rotate_vertically)
        {
          plugin->rotate_vertically = rotate_vertically;
          clock_plugin_set_mode (plugin);
        }
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
      break;
    }
}



static gboolean
clock_plugin_leave_notify_event (GtkWidget        *widget,
                                 GdkEventCrossing *event,
                                 ClockPlugin      *plugin)
{
  /* stop a running tooltip timeout when we leave the widget */
  if (plugin->tooltip_timeout != NULL)
    {
      clock_time_timeout_free (plugin->tooltip_timeout);
      plugin->tooltip_timeout = NULL;
    }

  return FALSE;
}



static gboolean
clock_plugin_enter_notify_event (GtkWidget        *widget,
                                 GdkEventCrossing *event,
                                 ClockPlugin      *plugin)
{
  guint        interval;

  /* start the tooltip timeout if needed */
  /* don't bother with hooking up the sleep monitor here */
  if (plugin->tooltip_timeout == NULL)
    {
      interval = clock_time_interval_from_format (plugin->tooltip_format);
      plugin->tooltip_timeout = clock_time_timeout_new (interval, plugin->time, /*sleep_monitor*/ NULL,
                                                        G_CALLBACK (clock_plugin_tooltip), plugin);
    }

  return FALSE;
}



static gboolean
clock_plugin_button_press_event (GtkWidget      *widget,
                                 GdkEventButton *event,
                                 ClockPlugin    *plugin)
{
  GError      *error = NULL;

  if (event->button == 1 || event->button == 2)
    {
      if (event->type == GDK_BUTTON_PRESS &&
          panel_str_is_empty (plugin->command))
        {
          /* toggle calendar window visibility */
          if (plugin->calendar_window == NULL
              || !gtk_widget_get_visible (GTK_WIDGET (plugin->calendar_window)))
            {
              clock_plugin_popup_calendar (plugin);
              if (event->button == 1 && !(event->state & GDK_CONTROL_MASK))
                clock_plugin_pointer_grab (plugin, GTK_WIDGET (plugin->calendar_window), TRUE, event->time);
            }
          else
            {
              clock_plugin_hide_calendar (plugin);
            }

          return TRUE;
        }
      else if (event->type == GDK_BUTTON_PRESS
               && !panel_str_is_empty (plugin->command))
        {
          /* launch command */
          if (!xfce_spawn_command_line (gtk_widget_get_screen (widget),
                                        plugin->command, FALSE,
                                        FALSE, TRUE, &error))
            {
              xfce_dialog_show_error (NULL, error,
                                      _("Failed to execute clock command"));
              g_error_free (error);
            }

          return TRUE;
        }
      return TRUE;
    }

  /* bypass GTK_TOGGLE_BUTTON's handler and go directly to the plugin's one */
  return (*GTK_WIDGET_CLASS (clock_plugin_parent_class)->button_press_event) (GTK_WIDGET (plugin), event);
}



static void
clock_plugin_construct (XfcePanelPlugin *panel_plugin)
{
  ClockPlugin         *plugin = XFCE_CLOCK_PLUGIN (panel_plugin);
  const PanelProperty  properties[] =
  {
    { "mode", G_TYPE_UINT },
    { "tooltip-format", G_TYPE_STRING },
    { "command", G_TYPE_STRING },
    { "rotate-vertically", G_TYPE_BOOLEAN },
    { "time-config-tool", G_TYPE_STRING },
    { NULL }
  };

  const PanelProperty  time_properties[] =
    {
      { "timezone", G_TYPE_STRING },
      { NULL }
    };

  /* show configure */
  xfce_panel_plugin_menu_show_configure (panel_plugin);

  /* connect all properties */
  panel_properties_bind (NULL, G_OBJECT (panel_plugin),
                         xfce_panel_plugin_get_property_base (panel_plugin),
                         properties, FALSE);

  panel_properties_bind (NULL, G_OBJECT (plugin->time),
                         xfce_panel_plugin_get_property_base (panel_plugin),
                         time_properties, FALSE);

  /* make sure a mode is set */
  if (plugin->mode == CLOCK_PLUGIN_MODE_DEFAULT)
    clock_plugin_set_mode (plugin);
}



static void
clock_plugin_free_data (XfcePanelPlugin *panel_plugin)
{
  ClockPlugin *plugin = XFCE_CLOCK_PLUGIN (panel_plugin);

  if (plugin->tooltip_timeout != NULL)
    clock_time_timeout_free (plugin->tooltip_timeout);

  clock_plugin_calendar_stop_timer (plugin);

  if (plugin->calendar_window != NULL)
    gtk_widget_destroy (plugin->calendar_window);

  g_object_unref (G_OBJECT (plugin->time));

  if (plugin->sleep_monitor != NULL)
    g_object_unref (G_OBJECT (plugin->sleep_monitor));

  g_free (plugin->tooltip_format);
  g_free (plugin->time_config_tool);
  g_free (plugin->command);
}



static gboolean
clock_plugin_size_changed (XfcePanelPlugin *panel_plugin,
                           gint             size)
{
  ClockPlugin *plugin = XFCE_CLOCK_PLUGIN (panel_plugin);
  gdouble      ratio;
  gint         ratio_size;
  gint         offset;

  if (plugin->clock == NULL)
    return TRUE;

  /* get the width:height ratio */
  g_object_get (G_OBJECT (plugin->clock), "size-ratio", &ratio, NULL);
  if (ratio > 0)
    {
      ratio_size = size;
      offset = 0;
    }
  else
    {
      ratio_size = -1;
      offset = 0;
    }

  /* set the clock size */
  if (xfce_panel_plugin_get_mode (panel_plugin) == XFCE_PANEL_PLUGIN_MODE_HORIZONTAL)
    {
      if (ratio > 0)
        {
          ratio_size = ceil (ratio_size * ratio);
          ratio_size += offset;
        }

      gtk_widget_set_size_request (GTK_WIDGET (panel_plugin), ratio_size, size);
    }
  else
    {
      if (ratio > 0)
        {
          ratio_size = ceil (ratio_size / ratio);
          ratio_size += offset;
        }

      gtk_widget_set_size_request (GTK_WIDGET (panel_plugin), size, ratio_size);
    }

  if (plugin->calendar_window != NULL
      && gtk_widget_get_visible (GTK_WIDGET (plugin->calendar_window)))
    clock_plugin_reposition_calendar (plugin);

  return TRUE;
}



static void
clock_plugin_size_ratio_changed (XfcePanelPlugin *panel_plugin)
{
  clock_plugin_size_changed (panel_plugin, xfce_panel_plugin_get_size (panel_plugin));
}



static void
clock_plugin_mode_changed (XfcePanelPlugin     *panel_plugin,
                           XfcePanelPluginMode  mode)
{
  ClockPlugin    *plugin = XFCE_CLOCK_PLUGIN (panel_plugin);
  GtkOrientation  orientation;

  if (plugin->rotate_vertically)
    {
      orientation = (mode == XFCE_PANEL_PLUGIN_MODE_VERTICAL) ?
        GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL;
      g_object_set (G_OBJECT (plugin->clock), "orientation", orientation, NULL);
    }

  /* do a size update */
  clock_plugin_size_changed (panel_plugin, xfce_panel_plugin_get_size (panel_plugin));
}



static void
clock_plugin_screen_position_changed (XfcePanelPlugin    *panel_plugin,
                                      XfceScreenPosition  position)
{
  ClockPlugin *plugin = XFCE_CLOCK_PLUGIN (panel_plugin);

  if (plugin->calendar_window != NULL
      && gtk_widget_get_visible (GTK_WIDGET (plugin->calendar_window)))
    clock_plugin_reposition_calendar (plugin);
}



static void
clock_plugin_configure_plugin_mode_changed (GtkComboBox       *combo,
                                            ClockPluginDialog *dialog)
{
  guint    i, active, mode;
  GObject *object;
  struct {
    const gchar *widget;
    const gchar *binding;
    const gchar *property;
  } names[] = {
    { "show-seconds", "show-seconds", "active" },
    { "binary-box", "binary-mode", "active" },
    { "show-military", "show-military", "active" },
    { "flash-separators", "flash-separators", "active" },
    { "show-meridiem", "show-meridiem", "active" },
    { "digital-box", "digital-layout", "active" },
    { "digital-box", "digital-date-format", "text" },
    { "digital-box", "digital-time-format", "text" },
    { "digital-box", "digital-date-font", "font-name" },
    { "digital-box", "digital-time-font", "font-name" },
    { "fuzziness-box", "fuzziness", "value" },
    { "show-inactive", "show-inactive", "active" },
    { "show-grid", "show-grid", "active" },
  };

  panel_return_if_fail (GTK_IS_COMBO_BOX (combo));
  panel_return_if_fail (GTK_IS_BUILDER (dialog->builder));
  panel_return_if_fail (XFCE_IS_CLOCK_PLUGIN (dialog->plugin));

  /* the active items for each mode */
  mode = gtk_combo_box_get_active (combo);
  switch (mode)
    {
    case CLOCK_PLUGIN_MODE_ANALOG:
      active = 1 << 1;
      break;

    case CLOCK_PLUGIN_MODE_BINARY:
      active = 1 << 1 | 1 << 2 | 1 << 12 | 1 << 13;
      break;

    case CLOCK_PLUGIN_MODE_DIGITAL:
      active = 1 << 6 | 1 << 7 | 1 << 8 | 1 << 9 | 1 << 10;
      break;

    case CLOCK_PLUGIN_MODE_FUZZY:
      active = 1 << 11;
      break;

    case CLOCK_PLUGIN_MODE_LCD:
      active = 1 << 1 | 1 << 3 | 1 << 4 | 1 << 5;
      break;

    default:
      panel_assert_not_reached ();
      active = 0;
      break;
    }

  /* show or hide the dialog widgets */
  for (i = 0; i < G_N_ELEMENTS (names); i++)
    {
      object = gtk_builder_get_object (dialog->builder, names[i].widget);
      panel_return_if_fail (GTK_IS_WIDGET (object));
      if (PANEL_HAS_FLAG (active, 1 << (i + 1)))
        gtk_widget_show (GTK_WIDGET (object));
      else
        gtk_widget_hide (GTK_WIDGET (object));
    }

  /* make sure the new mode is set */
  if (dialog->plugin->mode != mode)
    g_object_set (G_OBJECT (dialog->plugin), "mode", mode, NULL);
  panel_return_if_fail (G_IS_OBJECT (dialog->plugin->clock));

  /* connect the bindings */
  for (i = 0; i < G_N_ELEMENTS (names); i++)
    {
      if (PANEL_HAS_FLAG (active, 1 << (i + 1)))
        {
          object = gtk_builder_get_object (dialog->builder, names[i].binding);
          panel_return_if_fail (G_IS_OBJECT (object));
          g_object_bind_property (G_OBJECT (dialog->plugin->clock), names[i].binding,
                                  G_OBJECT (object), names[i].property,
                                  G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);
        }
    }
}



static void
clock_plugin_digital_layout_changed (GtkComboBox       *combo,
                                     ClockPluginDialog *dialog)
{
  guint    mode;
  GObject *date_box, *time_box;

  panel_return_if_fail (GTK_IS_COMBO_BOX (combo));
  panel_return_if_fail (GTK_IS_BUILDER (dialog->builder));
  panel_return_if_fail (XFCE_IS_CLOCK_PLUGIN (dialog->plugin));

  date_box = gtk_builder_get_object (dialog->builder, "digital-date");
  time_box = gtk_builder_get_object (dialog->builder, "digital-time");

  /* the active items for each mode */
  mode = gtk_combo_box_get_active (combo);
  switch (mode)
    {
    case CLOCK_PLUGIN_DIGITAL_FORMAT_DATE:
      gtk_widget_show (GTK_WIDGET (date_box));
      gtk_widget_hide (GTK_WIDGET (time_box));
      break;

    case CLOCK_PLUGIN_DIGITAL_FORMAT_TIME:
      gtk_widget_hide (GTK_WIDGET (date_box));
      gtk_widget_show (GTK_WIDGET (time_box));
      break;

    case CLOCK_PLUGIN_DIGITAL_FORMAT_DATE_TIME:
      gtk_widget_show (GTK_WIDGET (date_box));
      gtk_widget_show (GTK_WIDGET (time_box));
      break;

    case CLOCK_PLUGIN_DIGITAL_FORMAT_TIME_DATE:
      gtk_widget_show (GTK_WIDGET (date_box));
      gtk_widget_show (GTK_WIDGET (time_box));
      break;

    default:
      panel_assert_not_reached ();
      break;
    }
}



static void
clock_plugin_configure_plugin_chooser_changed (GtkComboBox *combo,
                                               GtkEntry    *entry)
{
  GtkTreeIter   iter;
  GtkTreeModel *model;
  gchar        *format;

  panel_return_if_fail (GTK_IS_COMBO_BOX (combo));
  panel_return_if_fail (GTK_IS_ENTRY (entry));

  if (gtk_combo_box_get_active_iter (combo, &iter))
    {
      model = gtk_combo_box_get_model (combo);
      gtk_tree_model_get (model, &iter, COLUMN_FORMAT, &format, -1);

      if (format != NULL)
        {
          gtk_entry_set_text (entry, format);
          gtk_widget_hide (GTK_WIDGET (entry));
          g_free (format);
        }
      else
        {
          gtk_widget_show (GTK_WIDGET (entry));
        }
    }
}



static gboolean
clock_plugin_configure_plugin_chooser_separator (GtkTreeModel *model,
                                                 GtkTreeIter  *iter,
                                                 gpointer      user_data)
{
  gboolean separator;

  gtk_tree_model_get (model, iter, COLUMN_SEPARATOR, &separator, -1);

  return separator;
}



static void
clock_plugin_validate_format_specifier (GtkEntry    *entry,
                                        const gchar *format,
                                        ClockPlugin *plugin)
{
  GtkStyleContext *context;

  context = gtk_widget_get_style_context (GTK_WIDGET (entry));

  if (!clock_time_strdup_strftime (plugin->time, format))
    gtk_style_context_add_class (context, "error");
  else
    gtk_style_context_remove_class (context, "error");
}



static void
clock_plugin_validate_entry_text (GtkEditable *entry,
                                  gpointer     user_data)
{
  ClockPlugin *plugin = user_data;

  clock_plugin_validate_format_specifier (GTK_ENTRY (entry),
                                          gtk_entry_get_text (GTK_ENTRY (entry)),
                                          plugin);
}



static void
clock_plugin_validate_timezone (GtkEntry    *entry,
                                const gchar *format,
                                ClockPlugin *plugin)
{
  GtkStyleContext *context;
  gchar           *filename;

  context = gtk_widget_get_style_context (GTK_WIDGET (entry));

  if (strcmp (format, "") != 0)
    {
      filename = g_build_filename (ZONEINFO_DIR, format, NULL);

      if (!g_file_test (filename, G_FILE_TEST_IS_REGULAR))
        gtk_style_context_add_class (context, "error");
      else
        gtk_style_context_remove_class (context, "error");
    }
  else
    {
      gtk_style_context_remove_class (context, "error");
    }
}



static void
clock_plugin_validate_entry_tz (GtkEditable *entry,
                                gpointer     user_data)
{
  ClockPlugin *plugin = user_data;

  clock_plugin_validate_timezone (GTK_ENTRY (entry),
                                  gtk_entry_get_text (GTK_ENTRY (entry)),
                                  plugin);
}



static gboolean
clock_plugin_tz_match_func (GtkEntryCompletion *completion,
                            const gchar *key,
                            GtkTreeIter *iter,
                            gpointer user_data)
{
  gchar *item = NULL;
  gchar *normalized_string;
  gchar *case_normalized_string;
  GtkTreeModel *model;

  gboolean ret = FALSE;

  model = gtk_entry_completion_get_model (completion);

  gtk_tree_model_get (model, iter, 0, &item, -1);

  if (item != NULL)
    {
      normalized_string = g_utf8_normalize (item, -1, G_NORMALIZE_ALL);

      if (normalized_string != NULL)
        {
          case_normalized_string = g_utf8_casefold (normalized_string, -1);

          if (strstr (case_normalized_string, key))
            ret = TRUE;

          g_free (case_normalized_string);
        }
      g_free (normalized_string);
    }
  g_free (item);

  return ret;
}



static void
clock_plugin_configure_plugin_chooser_fill (ClockPlugin *plugin,
                                            GtkComboBox *combo,
                                            GtkEntry    *entry,
                                            const gchar *formats[])
{
  guint         i;
  GtkListStore *store;
  gchar        *preview;
  GtkTreeIter   iter;
  const gchar  *active_format;
  gboolean      has_active = FALSE;

  panel_return_if_fail (XFCE_IS_CLOCK_PLUGIN (plugin));
  panel_return_if_fail (GTK_IS_COMBO_BOX (combo));
  panel_return_if_fail (GTK_IS_ENTRY (entry));

  gtk_combo_box_set_row_separator_func (combo,
      clock_plugin_configure_plugin_chooser_separator, NULL, NULL);

  store = gtk_list_store_new (N_COLUMNS, G_TYPE_STRING, G_TYPE_BOOLEAN, G_TYPE_STRING);
  gtk_combo_box_set_model (combo, GTK_TREE_MODEL (store));

  active_format = gtk_entry_get_text (entry);

  for (i = 0; formats[i] != NULL; i++)
    {
      preview = clock_time_strdup_strftime (plugin->time, _(formats[i]));
      if (preview)
        {
          gtk_list_store_insert_with_values (store, &iter, i,
            COLUMN_FORMAT, _(formats[i]),
            COLUMN_TEXT, preview, -1);

          g_free (preview);

          if (has_active == FALSE
            && !panel_str_is_empty (active_format)
            && strcmp (active_format, formats[i]) == 0)
            {
              gtk_combo_box_set_active_iter (combo, &iter);
              gtk_widget_hide (GTK_WIDGET (entry));
              has_active = TRUE;

            }
        }
      else
        g_warning ("Getting a time preview failed for format specifier %s, so "
                    "omitting it from the list of default formats.", formats[i]);
    }

  gtk_list_store_insert_with_values (store, NULL, i++,
                                     COLUMN_SEPARATOR, TRUE, -1);

  gtk_list_store_insert_with_values (store, &iter, i++,
                                     COLUMN_TEXT, _("Custom Format"), -1);
  if (!has_active)
    {
      gtk_combo_box_set_active_iter (combo, &iter);
      gtk_widget_show (GTK_WIDGET (entry));
      clock_plugin_validate_format_specifier (entry,
                                              gtk_entry_get_text (entry),
                                              plugin);
    }

  g_signal_connect (G_OBJECT (combo), "changed",
      G_CALLBACK (clock_plugin_configure_plugin_chooser_changed), entry);

  g_object_unref (G_OBJECT (store));
}



static void
clock_plugin_configure_plugin_free (gpointer user_data)
{
  ClockPluginDialog *dialog = user_data;

  if (dialog->zonecompletion_idle != 0)
    g_source_remove (dialog->zonecompletion_idle);

  g_slice_free (ClockPluginDialog, dialog);
}



static void
clock_plugin_configure_config_tool_changed (ClockPluginDialog *dialog)
{
  GObject *object;
  gchar   *path;

  panel_return_if_fail (GTK_IS_BUILDER (dialog->builder));
  panel_return_if_fail (XFCE_IS_CLOCK_PLUGIN (dialog->plugin));

  object = gtk_builder_get_object (dialog->builder, "run-time-config-tool");
  panel_return_if_fail (GTK_IS_BUTTON (object));
  path = g_find_program_in_path (dialog->plugin->time_config_tool);
  gtk_widget_set_visible (GTK_WIDGET (object), path != NULL);
  g_free (path);
}



static void
clock_plugin_configure_run_config_tool (GtkWidget   *button,
                                        ClockPlugin *plugin)
{
  GError *error = NULL;

  panel_return_if_fail (XFCE_IS_CLOCK_PLUGIN (plugin));

  if (!xfce_spawn_command_line (gtk_widget_get_screen (button),
                                plugin->time_config_tool,
                                FALSE, FALSE, TRUE, &error))
    {
      xfce_dialog_show_error (NULL, error, _("Failed to execute command \"%s\"."), plugin->time_config_tool);
      g_error_free (error);
    }
}



static void
clock_plugin_configure_zoneinfo_model_insert (GtkListStore *store,
                                              const gchar  *parent)
{
  gchar       *filename;
  GtkTreeIter  iter;
  GDir        *dir;
  const gchar *name;
  gsize        dirlen = strlen (ZONEINFO_DIR);

  panel_return_if_fail (GTK_IS_LIST_STORE (store));

  if (g_str_has_suffix (parent, "posix") || g_str_has_suffix (parent, "right"))
    return;

  dir = g_dir_open (parent, 0, NULL);
  if (dir == NULL)
    return;

  for (;;)
    {
      name = g_dir_read_name (dir);
      if (name == NULL)
        break;

      filename = g_build_filename (parent, name, NULL);

      if (g_file_test (filename, G_FILE_TEST_IS_DIR))
        {
          if (!g_file_test (filename, G_FILE_TEST_IS_SYMLINK))
            clock_plugin_configure_zoneinfo_model_insert (store, filename);
        }
      else
        {
          gtk_list_store_append (store, &iter);
          gtk_list_store_set (store, &iter, 0, filename + dirlen, -1);
        }

      g_free (filename);
    }

  g_dir_close (dir);
}



static gboolean
clock_plugin_configure_zoneinfo_model (gpointer data)
{
  ClockPluginDialog  *dialog = data;
  GtkEntryCompletion *completion;
  GtkListStore       *store;
  GObject            *object;

  dialog->zonecompletion_idle = 0;

  object = gtk_builder_get_object (dialog->builder, "timezone-name");
  panel_return_val_if_fail (GTK_IS_ENTRY (object), FALSE);

  /* build timezone model */
  store = gtk_list_store_new (1, G_TYPE_STRING);
  clock_plugin_configure_zoneinfo_model_insert (store, ZONEINFO_DIR);
  gtk_tree_sortable_set_sort_column_id (GTK_TREE_SORTABLE (store), 0, GTK_SORT_ASCENDING);

  completion = gtk_entry_completion_new ();
  gtk_entry_completion_set_model (completion, GTK_TREE_MODEL (store));
  gtk_entry_completion_set_match_func (completion, clock_plugin_tz_match_func, NULL, NULL);
  g_object_unref (G_OBJECT (store));

  gtk_entry_set_completion (GTK_ENTRY (object), completion);
  gtk_entry_completion_set_popup_single_match (completion, TRUE);
  gtk_entry_completion_set_text_column (completion, 0);

  g_object_unref (G_OBJECT (completion));

  return FALSE;
}



static void
clock_plugin_configure_plugin (XfcePanelPlugin *panel_plugin)
{
  ClockPlugin       *plugin = XFCE_CLOCK_PLUGIN (panel_plugin);
  ClockPluginDialog *dialog;
  GtkBuilder        *builder;
  GObject           *window;
  GObject           *object;
  GObject           *combo;

  panel_return_if_fail (XFCE_IS_CLOCK_PLUGIN (plugin));

  /* setup the dialog */
  PANEL_UTILS_LINK_4UI
  builder = panel_utils_builder_new (panel_plugin, clock_dialog_ui,
                                     clock_dialog_ui_length, &window);
  if (G_UNLIKELY (builder == NULL))
    return;

  dialog = g_slice_new0 (ClockPluginDialog);
  dialog->plugin = plugin;
  dialog->builder = builder;

  object = gtk_builder_get_object (builder, "run-time-config-tool");
  panel_return_if_fail (GTK_IS_BUTTON (object));
  g_signal_connect_swapped (G_OBJECT (plugin), "notify::time-config-tool",
                            G_CALLBACK (clock_plugin_configure_config_tool_changed),
                            dialog);
  clock_plugin_configure_config_tool_changed (dialog);
  g_signal_connect (G_OBJECT (object), "clicked",
      G_CALLBACK (clock_plugin_configure_run_config_tool), plugin);

  object = gtk_builder_get_object (builder, "timezone-name");
  panel_return_if_fail (GTK_IS_ENTRY (object));
  g_signal_connect (G_OBJECT (object), "changed",
                    G_CALLBACK (clock_plugin_validate_entry_tz), plugin);
  g_object_bind_property (G_OBJECT (plugin->time), "timezone",
                          G_OBJECT (object), "text",
                          G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);

  /* idle add the zone completion */
  dialog->zonecompletion_idle = gdk_threads_add_idle (clock_plugin_configure_zoneinfo_model, dialog);

  object = gtk_builder_get_object (builder, "mode");
  g_signal_connect_data (G_OBJECT (object), "changed",
      G_CALLBACK (clock_plugin_configure_plugin_mode_changed), dialog,
      (GClosureNotify) (void (*)(void)) clock_plugin_configure_plugin_free, 0);
  g_object_bind_property (G_OBJECT (plugin), "mode",
                          G_OBJECT (object), "active",
                          G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);

  object = gtk_builder_get_object (builder, "tooltip-format");
  g_object_bind_property (G_OBJECT (plugin), "tooltip-format",
                          G_OBJECT (object), "text",
                          G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);
  combo = gtk_builder_get_object (builder, "tooltip-chooser");
  clock_plugin_configure_plugin_chooser_fill (plugin,
                                              GTK_COMBO_BOX (combo),
                                              GTK_ENTRY (object),
                                              tooltip_formats);

  object = gtk_builder_get_object (builder, "command");
  g_object_bind_property (G_OBJECT (plugin), "command",
                          G_OBJECT (object), "text",
                          G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);

  object = gtk_builder_get_object (builder, "digital-layout");
  g_signal_connect (G_OBJECT (object), "changed",
      G_CALLBACK (clock_plugin_digital_layout_changed), dialog);
  clock_plugin_digital_layout_changed (GTK_COMBO_BOX (object), dialog);

  object = gtk_builder_get_object (builder, "digital-time-format");
  g_signal_connect (G_OBJECT (object), "changed",
                    G_CALLBACK (clock_plugin_validate_entry_text), plugin);
  combo = gtk_builder_get_object (builder, "digital-time-chooser");
  clock_plugin_configure_plugin_chooser_fill (plugin,
                                              GTK_COMBO_BOX (combo),
                                              GTK_ENTRY (object),
                                              digital_time_formats);

  object = gtk_builder_get_object (builder, "digital-date-format");
  g_signal_connect (G_OBJECT (object), "changed",
                    G_CALLBACK (clock_plugin_validate_entry_text), plugin);
  combo = gtk_builder_get_object (builder, "digital-date-chooser");
  clock_plugin_configure_plugin_chooser_fill (plugin,
                                              GTK_COMBO_BOX (combo),
                                              GTK_ENTRY (object),
                                              digital_date_formats);

  gtk_widget_show (GTK_WIDGET (window));
}



static void
clock_plugin_set_mode (ClockPlugin *plugin)
{
  const PanelProperty properties[][6] =
  {
    { /* analog */
      { "show-seconds", G_TYPE_BOOLEAN },
      { NULL },
    },
    { /* binary */
      { "show-seconds", G_TYPE_BOOLEAN },
      { "binary-mode", G_TYPE_UINT },
      { "show-inactive", G_TYPE_BOOLEAN },
      { "show-grid", G_TYPE_BOOLEAN },
      { NULL },
    },
    { /* digital */
      { "digital-layout", G_TYPE_UINT },
      { "digital-time-format", G_TYPE_STRING },
      { "digital-date-format", G_TYPE_STRING },
      { "digital-time-font", G_TYPE_STRING },
      { "digital-date-font", G_TYPE_STRING },
      { NULL },
    },
    { /* fuzzy */
      { "fuzziness", G_TYPE_UINT },
      { NULL },
    },
    { /* lcd */
      { "show-seconds", G_TYPE_BOOLEAN },
      { "show-military", G_TYPE_BOOLEAN },
      { "show-meridiem", G_TYPE_BOOLEAN },
      { "flash-separators", G_TYPE_BOOLEAN },
      { NULL },
    }
  };
  GtkOrientation      orientation;

  panel_return_if_fail (XFCE_IS_CLOCK_PLUGIN (plugin));

  if (plugin->clock != NULL)
    gtk_widget_destroy (plugin->clock);

  /* create a new clock */
  if (plugin->mode == CLOCK_PLUGIN_MODE_ANALOG)
    plugin->clock = xfce_clock_analog_new (plugin->time, plugin->sleep_monitor);
  else if (plugin->mode == CLOCK_PLUGIN_MODE_BINARY)
    plugin->clock = xfce_clock_binary_new (plugin->time, plugin->sleep_monitor);
  else if (plugin->mode == CLOCK_PLUGIN_MODE_DIGITAL)
    plugin->clock = xfce_clock_digital_new (plugin->time, plugin->sleep_monitor);
  else if (plugin->mode == CLOCK_PLUGIN_MODE_FUZZY)
    plugin->clock = xfce_clock_fuzzy_new (plugin->time, plugin->sleep_monitor);
  else
    plugin->clock = xfce_clock_lcd_new (plugin->time, plugin->sleep_monitor);


  if (plugin->rotate_vertically)
    {
      orientation =
        (xfce_panel_plugin_get_mode (XFCE_PANEL_PLUGIN (plugin))
         == XFCE_PANEL_PLUGIN_MODE_VERTICAL) ?
        GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL;
      g_object_set (G_OBJECT (plugin->clock), "orientation", orientation, NULL);
    }

  /* watch width/height changes */
  g_signal_connect_swapped (G_OBJECT (plugin->clock), "notify::size-ratio",
      G_CALLBACK (clock_plugin_size_ratio_changed), plugin);

  clock_plugin_size_changed (XFCE_PANEL_PLUGIN (plugin),
      xfce_panel_plugin_get_size (XFCE_PANEL_PLUGIN (plugin)));

  panel_properties_bind (NULL, G_OBJECT (plugin->clock),
                         xfce_panel_plugin_get_property_base (XFCE_PANEL_PLUGIN (plugin)),
                         properties[plugin->mode], FALSE);

  gtk_container_add (GTK_CONTAINER (plugin->button), plugin->clock);

  gtk_widget_show (plugin->clock);
}



static void
clock_plugin_reposition_calendar (ClockPlugin *plugin)
{
  gint x, y;

  xfce_panel_plugin_position_widget (XFCE_PANEL_PLUGIN (plugin),
                                     GTK_WIDGET (plugin->calendar_window),
                                     NULL, &x, &y);
  gtk_window_move (GTK_WINDOW (plugin->calendar_window), x, y);
}



/* ------------------------------------------------------------------------
 * Windows 11 style date/time flyout
 * ---------------------------------------------------------------------- */

#define CAL_CSS \
  ".xfce-win11-cal { background-color: transparent; }" \
  ".win11-cal-root { background-color: #262626; border: 1px solid #000000;" \
  "  border-radius: 0; color: #ffffff; }" \
  ".win11-cal-header { background-color: #202020; padding: 16px 20px 14px 20px;" \
  "  border-radius: 0; border-bottom: 1px solid #000000; }" \
  ".win11-cal-time { font-size: 26px; font-weight: 600; color: #ffffff; }" \
  ".win11-cal-date { font-size: 13px; color: #c8c8c8; }" \
  ".win11-cal-body { padding: 8px 16px 14px 16px; }" \
  ".win11-cal-month { font-size: 14px; font-weight: 600; color: #ffffff; }" \
  ".win11-cal-title { background-image: none; background-color: transparent; border: none;" \
  "  box-shadow: none; text-shadow: none; padding: 0 10px; min-height: 32px; border-radius: 4px; }" \
  ".win11-cal-title:disabled .win11-cal-month { color: #8a8a8a; }" \
  ".win11-cal-title:hover { background-color: rgba(255,255,255,0.08); }" \
  ".win11-cal-mcell { background-image: none; background-color: transparent; box-shadow: none;" \
  "  text-shadow: none; color: #ffffff; font-size: 13px; padding: 0; margin: 1px;" \
  "  min-width: 64px; min-height: 64px; border: 2px solid transparent; border-radius: 34px; }" \
  ".win11-cal-mcell:hover { background-color: rgba(255,255,255,0.10); }" \
  ".win11-cal-mcell.other { color: #7d7d7d; }" \
  ".win11-cal-mcell.today { background-color: #4cc2ff; color: #000000; font-weight: 600; }" \
  ".win11-cal-mcell.today:hover { background-color: #70d0ff; }" \
  ".win11-cal-nav, .win11-cal-toggle { background-image: none; background-color: transparent;" \
  "  border: none; box-shadow: none; text-shadow: none; color: #c8c8c8; padding: 0;" \
  "  min-width: 30px; min-height: 30px; border-radius: 4px; }" \
  ".win11-cal-nav { font-size: 8px; }" \
  ".win11-cal-nav:hover { background-color: rgba(255,255,255,0.08); }" \
  ".win11-cal-toggle { background-color: rgba(255,255,255,0.06); }" \
  ".win11-cal-toggle:hover { background-color: rgba(255,255,255,0.12); }" \
  ".win11-cal-dow { font-size: 12px; font-weight: 600; color: #ffffff; }" \
  ".win11-cal-day { background-image: none; background-color: transparent; box-shadow: none;" \
  "  text-shadow: none; color: #ffffff; font-size: 13px; padding: 0; margin: 1px;" \
  "  min-width: 36px; min-height: 36px; border: 2px solid transparent; border-radius: 20px; }" \
  ".win11-cal-day:hover { background-color: rgba(255,255,255,0.10); }" \
  ".win11-cal-day.other { color: #7d7d7d; }" \
  ".win11-cal-day.selected { border-color: #4cc2ff; }" \
  ".win11-cal-day.today { background-color: #4cc2ff; color: #000000; font-weight: 600; }" \
  ".win11-cal-day.today:hover { background-color: #70d0ff; }"

#define CAL_YMD(y, m, d) ((y) * 10000 + (m) * 100 + (d))



static void
clock_plugin_calendar_add_class (GtkWidget   *widget,
                                 const gchar *name)
{
  gtk_style_context_add_class (gtk_widget_get_style_context (widget), name);
}



static void
clock_plugin_calendar_stop_timer (ClockPlugin *plugin)
{
  if (plugin->cal_timeout != 0)
    {
      g_source_remove (plugin->cal_timeout);
      plugin->cal_timeout = 0;
    }
}



static void clock_plugin_calendar_day_clicked (GtkButton *button, ClockPlugin *plugin);



static void
clock_plugin_calendar_rebuild (ClockPlugin *plugin)
{
  GList     *children, *li;
  GDateTime *first, *start, *cell;
  gint       offset, i, y, m, d, ymd;
  gchar     *text;
  GtkWidget *button;

  /* drop the old day buttons */
  children = gtk_container_get_children (GTK_CONTAINER (plugin->cal_days));
  for (li = children; li != NULL; li = li->next)
    gtk_widget_destroy (GTK_WIDGET (li->data));
  g_list_free (children);

  /* use UTC for the pure date maths so DST never shifts a day */
  first = g_date_time_new_utc (plugin->cal_year, plugin->cal_month, 1, 0, 0, 0);
  if (first == NULL)
    return;

  text = g_date_time_format (first, "%B %Y");
  gtk_label_set_text (GTK_LABEL (plugin->cal_month_label), text);
  g_free (text);

  /* weeks start on sunday, like the windows 11 screenshot (1 = monday .. 7 = sunday) */
  offset = g_date_time_get_day_of_week (first) % 7;
  start = g_date_time_add_days (first, -offset);

  for (i = 0; i < 42; i++)
    {
      cell = g_date_time_add_days (start, i);
      y = g_date_time_get_year (cell);
      m = g_date_time_get_month (cell);
      d = g_date_time_get_day_of_month (cell);
      ymd = CAL_YMD (y, m, d);

      text = g_strdup_printf ("%d", d);
      button = gtk_button_new_with_label (text);
      g_free (text);

      gtk_button_set_relief (GTK_BUTTON (button), GTK_RELIEF_NONE);
      gtk_widget_set_focus_on_click (button, FALSE);
      clock_plugin_calendar_add_class (button, "win11-cal-day");
      if (y != plugin->cal_year || m != plugin->cal_month)
        clock_plugin_calendar_add_class (button, "other");
      if (ymd == plugin->cal_selected)
        clock_plugin_calendar_add_class (button, "selected");
      if (ymd == plugin->cal_today)
        clock_plugin_calendar_add_class (button, "today");

      g_object_set_data (G_OBJECT (button), "ymd", GINT_TO_POINTER (ymd));
      g_signal_connect (G_OBJECT (button), "clicked",
                        G_CALLBACK (clock_plugin_calendar_day_clicked), plugin);

      gtk_grid_attach (GTK_GRID (plugin->cal_days), button, i % 7, i / 7, 1, 1);
      gtk_widget_show (button);

      g_date_time_unref (cell);
    }

  g_date_time_unref (start);
  g_date_time_unref (first);
}



static void clock_plugin_calendar_month_clicked (GtkButton *button, ClockPlugin *plugin);



static void
clock_plugin_calendar_rebuild_months (ClockPlugin *plugin)
{
  GList     *children, *li;
  GDateTime *dt;
  gint       i, y, m, ym;
  gchar     *text;
  GtkWidget *button;

  children = gtk_container_get_children (GTK_CONTAINER (plugin->cal_months));
  for (li = children; li != NULL; li = li->next)
    gtk_widget_destroy (GTK_WIDGET (li->data));
  g_list_free (children);

  /* the title shows the year while picking a month */
  text = g_strdup_printf ("%d", plugin->cal_year);
  gtk_label_set_text (GTK_LABEL (plugin->cal_month_label), text);
  g_free (text);

  /* 12 months of the year + the first 4 months of the next year (dimmed) */
  for (i = 0; i < 16; i++)
    {
      y = plugin->cal_year + i / 12;
      m = i % 12 + 1;
      ym = y * 100 + m;

      dt = g_date_time_new_utc (y, m, 1, 0, 0, 0);
      if (dt == NULL)
        continue;
      text = g_date_time_format (dt, "%b");
      g_date_time_unref (dt);

      button = gtk_button_new_with_label (text);
      g_free (text);
      gtk_button_set_relief (GTK_BUTTON (button), GTK_RELIEF_NONE);
      gtk_widget_set_focus_on_click (button, FALSE);
      gtk_widget_set_halign (button, GTK_ALIGN_CENTER);
      gtk_widget_set_valign (button, GTK_ALIGN_CENTER);
      clock_plugin_calendar_add_class (button, "win11-cal-mcell");
      if (y != plugin->cal_year)
        clock_plugin_calendar_add_class (button, "other");
      if (ym == plugin->cal_today / 100)
        clock_plugin_calendar_add_class (button, "today");

      g_object_set_data (G_OBJECT (button), "ym", GINT_TO_POINTER (ym));
      g_signal_connect (G_OBJECT (button), "clicked",
                        G_CALLBACK (clock_plugin_calendar_month_clicked), plugin);

      gtk_grid_attach (GTK_GRID (plugin->cal_months), button, i % 4, i / 4, 1, 1);
      gtk_widget_show (button);
    }
}



static void clock_plugin_calendar_year_clicked (GtkButton *button, ClockPlugin *plugin);



static void
clock_plugin_calendar_rebuild_years (ClockPlugin *plugin)
{
  GList     *children, *li;
  gint       i, y, start;
  gchar     *text;
  GtkWidget *button;

  children = gtk_container_get_children (GTK_CONTAINER (plugin->cal_years));
  for (li = children; li != NULL; li = li->next)
    gtk_widget_destroy (GTK_WIDGET (li->data));
  g_list_free (children);

  /* decade of the shown year, e.g. "2020 - 2029" */
  start = plugin->cal_year / 10 * 10;
  text = g_strdup_printf ("%d - %d", start, start + 9);
  gtk_label_set_text (GTK_LABEL (plugin->cal_month_label), text);
  g_free (text);

  /* 2 years of the previous decade, the decade itself, 4 of the next (dimmed) */
  for (i = 0; i < 16; i++)
    {
      y = start - 2 + i;
      if (y < 1 || y > 9999)
        continue;

      text = g_strdup_printf ("%d", y);
      button = gtk_button_new_with_label (text);
      g_free (text);
      gtk_button_set_relief (GTK_BUTTON (button), GTK_RELIEF_NONE);
      gtk_widget_set_focus_on_click (button, FALSE);
      gtk_widget_set_halign (button, GTK_ALIGN_CENTER);
      gtk_widget_set_valign (button, GTK_ALIGN_CENTER);
      clock_plugin_calendar_add_class (button, "win11-cal-mcell");
      if (y < start || y > start + 9)
        clock_plugin_calendar_add_class (button, "other");
      if (y == plugin->cal_today / 10000)
        clock_plugin_calendar_add_class (button, "today");

      g_object_set_data (G_OBJECT (button), "year", GINT_TO_POINTER (y));
      g_signal_connect (G_OBJECT (button), "clicked",
                        G_CALLBACK (clock_plugin_calendar_year_clicked), plugin);

      gtk_grid_attach (GTK_GRID (plugin->cal_years), button, i % 4, i / 4, 1, 1);
      gtk_widget_show (button);
    }
}



/* redraw whichever view (days, months or years) is active */
static void
clock_plugin_calendar_refresh (ClockPlugin *plugin)
{
  if (plugin->cal_view == 2)
    {
      clock_plugin_calendar_rebuild_years (plugin);
      gtk_stack_set_visible_child_name (GTK_STACK (plugin->cal_stack), "years");
    }
  else if (plugin->cal_view == 1)
    {
      clock_plugin_calendar_rebuild_months (plugin);
      gtk_stack_set_visible_child_name (GTK_STACK (plugin->cal_stack), "months");
    }
  else
    {
      clock_plugin_calendar_rebuild (plugin);
      gtk_stack_set_visible_child_name (GTK_STACK (plugin->cal_stack), "days");
    }

  /* the decade title is the top level: nothing above it to go to */
  gtk_widget_set_sensitive (plugin->cal_title, plugin->cal_view != 2);
}



static void
clock_plugin_calendar_month_clicked (GtkButton   *button,
                                     ClockPlugin *plugin)
{
  gint ym = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "ym"));

  plugin->cal_year = ym / 100;
  plugin->cal_month = ym % 100;
  plugin->cal_view = 0;
  clock_plugin_calendar_refresh (plugin);
}



static void
clock_plugin_calendar_year_clicked (GtkButton   *button,
                                    ClockPlugin *plugin)
{
  plugin->cal_year = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "year"));
  plugin->cal_view = 1;
  clock_plugin_calendar_refresh (plugin);
}



static void
clock_plugin_calendar_title_clicked (GtkButton   *button,
                                     ClockPlugin *plugin)
{
  /* days -> months -> years */
  if (plugin->cal_view < 2)
    plugin->cal_view++;
  clock_plugin_calendar_refresh (plugin);
}



static void
clock_plugin_calendar_day_clicked (GtkButton   *button,
                                   ClockPlugin *plugin)
{
  gint ymd = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "ymd"));

  plugin->cal_selected = ymd;
  plugin->cal_year = ymd / 10000;
  plugin->cal_month = (ymd / 100) % 100;
  clock_plugin_calendar_refresh (plugin);
}



static void
clock_plugin_calendar_change_month (ClockPlugin *plugin,
                                    gint         delta)
{
  if (plugin->cal_view != 0)
    {
      plugin->cal_year = CLAMP (plugin->cal_year + (plugin->cal_view == 2 ? delta * 10 : delta), 1, 9998);
      clock_plugin_calendar_refresh (plugin);
      return;
    }

  plugin->cal_month += delta;
  if (plugin->cal_month < 1)
    {
      plugin->cal_month = 12;
      plugin->cal_year--;
    }
  else if (plugin->cal_month > 12)
    {
      plugin->cal_month = 1;
      plugin->cal_year++;
    }

  plugin->cal_year = CLAMP (plugin->cal_year, 1, 9998);
  clock_plugin_calendar_refresh (plugin);
}



static void
clock_plugin_calendar_prev_clicked (GtkButton   *button,
                                    ClockPlugin *plugin)
{
  clock_plugin_calendar_change_month (plugin, -1);
}



static void
clock_plugin_calendar_next_clicked (GtkButton   *button,
                                    ClockPlugin *plugin)
{
  clock_plugin_calendar_change_month (plugin, 1);
}



static gboolean
clock_plugin_calendar_scroll_event (GtkWidget      *widget,
                                    GdkEventScroll *event,
                                    ClockPlugin    *plugin)
{
  if (plugin->cal_collapsed)
    return FALSE;

  if (event->direction == GDK_SCROLL_UP)
    clock_plugin_calendar_change_month (plugin, -1);
  else if (event->direction == GDK_SCROLL_DOWN)
    clock_plugin_calendar_change_month (plugin, 1);
  else if (event->direction == GDK_SCROLL_SMOOTH && event->delta_y != 0.0)
    clock_plugin_calendar_change_month (plugin, event->delta_y < 0.0 ? -1 : 1);
  else
    return FALSE;

  return TRUE;
}



static void
clock_plugin_calendar_toggle_clicked (GtkButton   *button,
                                      ClockPlugin *plugin)
{
  plugin->cal_collapsed = !plugin->cal_collapsed;

  gtk_widget_set_visible (plugin->cal_body, !plugin->cal_collapsed);
  gtk_image_set_from_icon_name (GTK_IMAGE (plugin->cal_toggle_image),
                                plugin->cal_collapsed ? "pan-up-symbolic" : "pan-down-symbolic",
                                GTK_ICON_SIZE_MENU);

  /* let the window shrink/grow, the size-allocate handler repositions it */
  gtk_window_resize (GTK_WINDOW (plugin->calendar_window), 1, 1);
}



static gboolean
clock_plugin_calendar_tick (gpointer user_data)
{
  ClockPlugin *plugin = user_data;
  GDateTime   *now;
  gchar       *time_text, *wd, *mo, *date_text;
  gint         ymd;

  if (plugin->cal_time_label == NULL)
    return TRUE;

  now = clock_time_get_time (plugin->time);

  time_text = g_date_time_format (now, "%H.%M.%S");
  if (g_strcmp0 (gtk_label_get_text (GTK_LABEL (plugin->cal_time_label)), time_text) != 0)
    gtk_label_set_text (GTK_LABEL (plugin->cal_time_label), time_text);
  g_free (time_text);

  /* "Minggu, 20 Desember" */
  wd = g_date_time_format (now, "%A");
  mo = g_date_time_format (now, "%B");
  date_text = g_strdup_printf ("%s, %d %s", wd, g_date_time_get_day_of_month (now), mo);
  if (g_strcmp0 (gtk_label_get_text (GTK_LABEL (plugin->cal_date_label)), date_text) != 0)
    gtk_label_set_text (GTK_LABEL (plugin->cal_date_label), date_text);
  g_free (date_text);
  g_free (wd);
  g_free (mo);

  /* midnight passed while the flyout was open: move the today marker */
  ymd = CAL_YMD (g_date_time_get_year (now),
                 g_date_time_get_month (now),
                 g_date_time_get_day_of_month (now));
  if (ymd != plugin->cal_today)
    {
      plugin->cal_today = ymd;
      clock_plugin_calendar_refresh (plugin);
    }

  g_date_time_unref (now);

  return TRUE;
}



static void
clock_plugin_calendar_size_allocate (GtkWidget     *window,
                                     GdkRectangle  *allocation,
                                     ClockPlugin   *plugin)
{
  if (gtk_widget_get_visible (window))
    clock_plugin_reposition_calendar (plugin);
}



static void
clock_plugin_calendar_setup_window (ClockPlugin *plugin)
{
  GdkScreen      *screen;
  GdkVisual      *visual;
  static gboolean css_loaded = FALSE;
  GtkCssProvider *provider;

  screen = gtk_widget_get_screen (plugin->calendar_window);

  /* rounded corners need an alpha channel (needs a compositor) */
  visual = gdk_screen_get_rgba_visual (screen);
  if (visual != NULL)
    gtk_widget_set_visual (plugin->calendar_window, visual);
  gtk_widget_set_app_paintable (plugin->calendar_window, TRUE);

  if (!css_loaded)
    {
      css_loaded = TRUE;
      provider = gtk_css_provider_new ();
      gtk_css_provider_load_from_data (provider, CAL_CSS, -1, NULL);
      gtk_style_context_add_provider_for_screen (screen, GTK_STYLE_PROVIDER (provider),
                                                 GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
      g_object_unref (provider);
    }

  clock_plugin_calendar_add_class (plugin->calendar_window, "xfce-win11-cal");

  gtk_widget_add_events (plugin->calendar_window, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
  g_signal_connect (G_OBJECT (plugin->calendar_window), "scroll-event",
                    G_CALLBACK (clock_plugin_calendar_scroll_event), plugin);
  g_signal_connect (G_OBJECT (plugin->calendar_window), "size-allocate",
                    G_CALLBACK (clock_plugin_calendar_size_allocate), plugin);
}



static void
clock_plugin_calendar_build (ClockPlugin *plugin)
{
  GtkWidget *root, *header, *titles, *toggle, *nav, *button, *dow, *label, *title, *daypage;
  GDateTime *dt;
  gchar     *text;
  gint       i;

  root = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  clock_plugin_calendar_add_class (root, "win11-cal-root");
  gtk_widget_set_size_request (root, 330, -1);

  /* header: big clock + date on the left, collapse button on the right */
  header = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  clock_plugin_calendar_add_class (header, "win11-cal-header");

  titles = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
  plugin->cal_time_label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (plugin->cal_time_label), 0.0);
  clock_plugin_calendar_add_class (plugin->cal_time_label, "win11-cal-time");
  plugin->cal_date_label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (plugin->cal_date_label), 0.0);
  clock_plugin_calendar_add_class (plugin->cal_date_label, "win11-cal-date");
  gtk_box_pack_start (GTK_BOX (titles), plugin->cal_time_label, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (titles), plugin->cal_date_label, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (header), titles, TRUE, TRUE, 0);

  toggle = gtk_button_new ();
  gtk_button_set_relief (GTK_BUTTON (toggle), GTK_RELIEF_NONE);
  gtk_widget_set_focus_on_click (toggle, FALSE);
  gtk_widget_set_valign (toggle, GTK_ALIGN_CENTER);
  clock_plugin_calendar_add_class (toggle, "win11-cal-toggle");
  plugin->cal_toggle_image = gtk_image_new_from_icon_name ("pan-down-symbolic", GTK_ICON_SIZE_MENU);
  gtk_container_add (GTK_CONTAINER (toggle), plugin->cal_toggle_image);
  g_signal_connect (G_OBJECT (toggle), "clicked",
                    G_CALLBACK (clock_plugin_calendar_toggle_clicked), plugin);
  gtk_box_pack_end (GTK_BOX (header), toggle, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (root), header, FALSE, FALSE, 0);

  /* body: month title + arrows, weekday names, 6x7 day grid */
  plugin->cal_body = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  clock_plugin_calendar_add_class (plugin->cal_body, "win11-cal-body");

  nav = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  plugin->cal_month_label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (plugin->cal_month_label), 0.0);
  clock_plugin_calendar_add_class (plugin->cal_month_label, "win11-cal-month");
  title = gtk_button_new ();
  plugin->cal_title = title;
  gtk_button_set_relief (GTK_BUTTON (title), GTK_RELIEF_NONE);
  gtk_widget_set_focus_on_click (title, FALSE);
  clock_plugin_calendar_add_class (title, "win11-cal-title");
  gtk_container_add (GTK_CONTAINER (title), plugin->cal_month_label);
  g_signal_connect (G_OBJECT (title), "clicked",
                    G_CALLBACK (clock_plugin_calendar_title_clicked), plugin);
  gtk_box_pack_start (GTK_BOX (nav), title, TRUE, TRUE, 0);

  button = gtk_button_new_with_label ("\xe2\x96\xb2"); /* ▲ */
  gtk_button_set_relief (GTK_BUTTON (button), GTK_RELIEF_NONE);
  gtk_widget_set_focus_on_click (button, FALSE);
  clock_plugin_calendar_add_class (button, "win11-cal-nav");
  g_signal_connect (G_OBJECT (button), "clicked",
                    G_CALLBACK (clock_plugin_calendar_prev_clicked), plugin);
  gtk_box_pack_start (GTK_BOX (nav), button, FALSE, FALSE, 0);

  button = gtk_button_new_with_label ("\xe2\x96\xbc"); /* ▼ */
  gtk_button_set_relief (GTK_BUTTON (button), GTK_RELIEF_NONE);
  gtk_widget_set_focus_on_click (button, FALSE);
  clock_plugin_calendar_add_class (button, "win11-cal-nav");
  g_signal_connect (G_OBJECT (button), "clicked",
                    G_CALLBACK (clock_plugin_calendar_next_clicked), plugin);
  gtk_box_pack_start (GTK_BOX (nav), button, FALSE, FALSE, 0);
  gtk_box_pack_start (GTK_BOX (plugin->cal_body), nav, FALSE, FALSE, 4);

  /* weekday names from the current locale, sunday first (2023-01-01 is a sunday) */
  dow = gtk_grid_new ();
  gtk_grid_set_column_homogeneous (GTK_GRID (dow), TRUE);
  for (i = 0; i < 7; i++)
    {
      dt = g_date_time_new_utc (2023, 1, 1 + i, 0, 0, 0);
      text = g_date_time_format (dt, "%a");
      label = gtk_label_new (text);
      clock_plugin_calendar_add_class (label, "win11-cal-dow");
      gtk_widget_set_size_request (label, -1, 34);
      gtk_grid_attach (GTK_GRID (dow), label, i, 0, 1, 1);
      g_free (text);
      g_date_time_unref (dt);
    }
  daypage = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_pack_start (GTK_BOX (daypage), dow, FALSE, FALSE, 0);

  plugin->cal_days = gtk_grid_new ();
  gtk_grid_set_column_homogeneous (GTK_GRID (plugin->cal_days), TRUE);
  gtk_grid_set_row_homogeneous (GTK_GRID (plugin->cal_days), TRUE);
  gtk_box_pack_start (GTK_BOX (daypage), plugin->cal_days, FALSE, FALSE, 0);

  plugin->cal_months = gtk_grid_new ();
  gtk_grid_set_column_homogeneous (GTK_GRID (plugin->cal_months), TRUE);
  gtk_grid_set_row_homogeneous (GTK_GRID (plugin->cal_months), TRUE);
  gtk_widget_set_vexpand (plugin->cal_months, TRUE);

  plugin->cal_years = gtk_grid_new ();
  gtk_grid_set_column_homogeneous (GTK_GRID (plugin->cal_years), TRUE);
  gtk_grid_set_row_homogeneous (GTK_GRID (plugin->cal_years), TRUE);
  gtk_widget_set_vexpand (plugin->cal_years, TRUE);

  /* both pages share the same size so the popup never jumps */
  plugin->cal_stack = gtk_stack_new ();
  gtk_stack_add_named (GTK_STACK (plugin->cal_stack), daypage, "days");
  gtk_stack_add_named (GTK_STACK (plugin->cal_stack), plugin->cal_months, "months");
  gtk_stack_add_named (GTK_STACK (plugin->cal_stack), plugin->cal_years, "years");
  gtk_box_pack_start (GTK_BOX (plugin->cal_body), plugin->cal_stack, FALSE, FALSE, 0);

  gtk_box_pack_start (GTK_BOX (root), plugin->cal_body, FALSE, FALSE, 0);

  gtk_container_add (GTK_CONTAINER (plugin->calendar_window), root);
  gtk_widget_show_all (root);
  gtk_widget_set_visible (plugin->cal_body, !plugin->cal_collapsed);
  gtk_image_set_from_icon_name (GTK_IMAGE (plugin->cal_toggle_image),
                                plugin->cal_collapsed ? "pan-up-symbolic" : "pan-down-symbolic",
                                GTK_ICON_SIZE_MENU);
}



static void
clock_plugin_calendar_show_event (GtkWidget   *calendar_window,
                                  ClockPlugin *plugin)
{
  GDateTime *time;

  panel_return_if_fail (XFCE_IS_PANEL_PLUGIN (plugin));

  /* always open on the current month with today selected */
  time = clock_time_get_time (plugin->time);
  plugin->cal_year = g_date_time_get_year (time);
  plugin->cal_month = g_date_time_get_month (time);
  plugin->cal_today = CAL_YMD (plugin->cal_year, plugin->cal_month,
                               g_date_time_get_day_of_month (time));
  plugin->cal_selected = plugin->cal_today;
  g_date_time_unref (time);

  plugin->cal_view = 0;
  clock_plugin_calendar_refresh (plugin);
  clock_plugin_calendar_tick (plugin);

  clock_plugin_calendar_stop_timer (plugin);
  plugin->cal_timeout = g_timeout_add (250, clock_plugin_calendar_tick, plugin);
}



static void
clock_plugin_pointer_ungrab (ClockPlugin *plugin,
                             GtkWidget   *widget)
{
  panel_return_if_fail (XFCE_IS_CLOCK_PLUGIN (plugin));

  if (plugin->seat != NULL && plugin->seat_grabbed)
    {
      gdk_seat_ungrab (plugin->seat);
      plugin->seat_grabbed = FALSE;
    }
}



static gboolean
clock_plugin_pointer_grab (ClockPlugin *plugin,
                           GtkWidget   *widget,
                           gboolean     keep,
                           guint32      activate_time)
{
  GdkWindow        *window;
  gboolean          grabbed = FALSE;
  guint             i;
  GdkDisplay       *display;
  GdkDevice        *device;

  window = gtk_widget_get_window (widget);

  device = gtk_get_current_event_device ();

  if (device == NULL)
    {
      display = gtk_widget_get_display (widget);
      plugin->seat = gdk_display_get_default_seat (display);
    }
  else
    {
      plugin->seat = gdk_device_get_seat (device);
    }

  /* don't try to get the grab for longer then 1/4 second */
  for (i = 0; i < (G_USEC_PER_SEC / 100 / 4); i++)
    {
      grabbed = plugin->seat_grabbed =
        plugin->seat != NULL &&
        gdk_seat_grab (plugin->seat, window,
                         GDK_SEAT_CAPABILITY_ALL, TRUE,
                         NULL, NULL, NULL, NULL) == GDK_GRAB_SUCCESS;
      if (grabbed)
        break;
      g_usleep (100);
    }

  /* release the grab */
  if (!keep)
    clock_plugin_pointer_ungrab (plugin, widget);

  if (!grabbed)
    {
      clock_plugin_pointer_ungrab (plugin, widget);
      g_printerr (PACKAGE_NAME ": Unable to get keyboard and mouse "
                  "grab. Popup failed.\n");
    }

  return grabbed;
}



static gboolean
clock_plugin_calendar_pointed (GtkWidget *calendar_window,
                               gdouble    x_root,
                               gdouble    y_root)
{
  gint          window_x, window_y;
  GtkAllocation allocation;

  if (gtk_widget_get_mapped (calendar_window))
    {
      gdk_window_get_position (gtk_widget_get_window (calendar_window), &window_x, &window_y);

      gtk_widget_get_allocation (calendar_window, &allocation);

      if (x_root >= window_x && x_root < window_x + allocation.width &&
          y_root >= window_y && y_root < window_y + allocation.height)
        return TRUE;
    }

  return FALSE;
}



static gboolean
clock_plugin_calendar_button_press_event (GtkWidget      *calendar_window,
                                          GdkEventButton *event,
                                          ClockPlugin    *plugin)
{
  if (event->type == GDK_BUTTON_PRESS &&
      !clock_plugin_calendar_pointed (calendar_window, event->x_root, event->y_root))
    {
      clock_plugin_hide_calendar (plugin);
      return TRUE;
    }

  return FALSE;
}



static gboolean
clock_plugin_calendar_key_press_event (GtkWidget      *calendar_window,
                                       GdkEventKey    *event,
                                       ClockPlugin    *plugin)
{
  if (event->type == GDK_KEY_PRESS && event->keyval == GDK_KEY_Escape)
    {
      clock_plugin_hide_calendar (plugin);
      return TRUE;
    }

  return FALSE;
}



static void
clock_plugin_popup_calendar (ClockPlugin *plugin)
{
  if (plugin->calendar_window == NULL)
    {
      plugin->calendar_window = gtk_window_new (GTK_WINDOW_TOPLEVEL);
      gtk_window_set_type_hint (GTK_WINDOW (plugin->calendar_window),
                                GDK_WINDOW_TYPE_HINT_UTILITY);
      gtk_window_set_decorated (GTK_WINDOW (plugin->calendar_window), FALSE);
      gtk_window_set_resizable (GTK_WINDOW (plugin->calendar_window), FALSE);
      gtk_window_set_skip_taskbar_hint(GTK_WINDOW (plugin->calendar_window), TRUE);
      gtk_window_set_skip_pager_hint(GTK_WINDOW (plugin->calendar_window), TRUE);
      gtk_window_set_keep_above (GTK_WINDOW (plugin->calendar_window), TRUE);
      gtk_window_stick (GTK_WINDOW (plugin->calendar_window));
      clock_plugin_calendar_setup_window (plugin);

      clock_plugin_calendar_build (plugin);
      g_signal_connect (G_OBJECT (plugin->calendar_window), "show",
                        G_CALLBACK (clock_plugin_calendar_show_event), plugin);
      g_signal_connect (G_OBJECT (plugin->calendar_window), "button-press-event",
                        G_CALLBACK (clock_plugin_calendar_button_press_event), plugin);
      g_signal_connect (G_OBJECT (plugin->calendar_window), "key-press-event",
                        G_CALLBACK (clock_plugin_calendar_key_press_event), plugin);
    }

  clock_plugin_reposition_calendar (plugin);
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (plugin->button), TRUE);
  gtk_widget_show (GTK_WIDGET (plugin->calendar_window));
  xfce_panel_plugin_block_autohide (XFCE_PANEL_PLUGIN (plugin), TRUE);
}



static void
clock_plugin_hide_calendar (ClockPlugin *plugin)
{
  /* calendar_window is initialized on the first call to clock_plugin_popup_calendar () */
  if (plugin->calendar_window == NULL)
    return;

  clock_plugin_calendar_stop_timer (plugin);
  clock_plugin_pointer_ungrab (plugin, GTK_WIDGET (plugin->calendar_window));
  gtk_widget_hide (GTK_WIDGET (plugin->calendar_window));
  xfce_panel_plugin_block_autohide (XFCE_PANEL_PLUGIN (plugin), FALSE);
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (plugin->button), FALSE);
}



static gboolean
clock_plugin_tooltip (gpointer user_data)
{
  ClockPlugin *plugin = XFCE_CLOCK_PLUGIN (user_data);
  gchar       *string;

  /* set the tooltip */
  string = clock_time_strdup_strftime (plugin->time, plugin->tooltip_format);
  gtk_widget_set_tooltip_markup (GTK_WIDGET (plugin), string);
  g_free (string);

  /* make sure the tooltip is up2date */
  gtk_widget_trigger_tooltip_query (GTK_WIDGET (plugin));

  /* keep the timeout running */
  return TRUE;
}
