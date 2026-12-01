/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "drivers.h"

#include <gio/gio.h>
#include <math.h>

typedef struct {
	grefcount refs;
	SensorDevice *device;
	GSubprocess *sample;
	guint timer;
	guint deadline;
} CameraLight;

static gboolean
camera_light_discover (GUdevDevice *device)
{
	return drv_check_udev_sensor_type (device, "xun-camera-light", "front camera");
}

static void
camera_light_unref (CameraLight *data)
{
	if (g_ref_count_dec (&data->refs))
		g_free (data);
}

static void
sample_finished (GObject *object, GAsyncResult *result, gpointer user_data)
{
	CameraLight *data = user_data;
	g_autofree gchar *output = NULL;
	GSubprocess *sample = G_SUBPROCESS (object);
	gchar *end;
	LightReadings readings = { .uses_lux = TRUE };
	gboolean valid = FALSE;

	g_clear_handle_id (&data->deadline, g_source_remove);
	if (g_subprocess_communicate_utf8_finish (sample, result, &output, NULL, NULL) &&
	    g_subprocess_get_successful (sample)) {
		readings.level = g_ascii_strtod (output, &end);
		valid = end != output && *g_strstrip (end) == '\0' &&
		        isfinite (readings.level) && readings.level >= 0;
	}

	g_clear_object (&data->sample);
	if (data->device && data->timer)
		data->device->callback_func (data->device, valid ? &readings : NULL,
		                            data->device->user_data);
	camera_light_unref (data);
}

static gboolean
abort_sample (gpointer user_data)
{
	CameraLight *data = user_data;

	data->deadline = 0;
	g_subprocess_force_exit (data->sample);
	return G_SOURCE_REMOVE;
}

static gboolean
sample_camera (gpointer user_data)
{
	CameraLight *data = user_data;

	if (data->sample)
		return G_SOURCE_CONTINUE;

	data->sample = g_subprocess_new (G_SUBPROCESS_FLAGS_STDOUT_PIPE |
	                                  G_SUBPROCESS_FLAGS_STDERR_SILENCE,
	                                NULL, "@camera-light@", NULL);
	if (data->sample) {
		data->deadline = g_timeout_add_seconds (5, abort_sample, data);
		g_ref_count_inc (&data->refs);
		g_subprocess_communicate_utf8_async (data->sample, NULL, NULL, sample_finished, data);
	} else {
		data->device->callback_func (data->device, NULL, data->device->user_data);
	}
	return G_SOURCE_CONTINUE;
}

static SensorDevice *
camera_light_open (GUdevDevice *device)
{
	SensorDevice *sensor = g_new0 (SensorDevice, 1);
	CameraLight *data = g_new0 (CameraLight, 1);

	g_ref_count_init (&data->refs);
	data->device = sensor;
	sensor->priv = data;
	sensor->name = g_strdup ("Front camera ambient light");
	return sensor;
}

static void
camera_light_set_polling (SensorDevice *device, gboolean enabled)
{
	CameraLight *data = device->priv;

	if (enabled && !data->timer) {
		data->timer = g_timeout_add_seconds (10, sample_camera, data);
		sample_camera (data);
	} else if (!enabled && data->timer) {
		g_clear_handle_id (&data->timer, g_source_remove);
		if (data->sample)
			g_subprocess_force_exit (data->sample);
	}
}

static void
camera_light_close (SensorDevice *device)
{
	CameraLight *data = device->priv;

	data->device = NULL;
	camera_light_unref (data);
	g_free (device);
}

SensorDriver xun_camera_light = {
	.driver_name = "Xun camera ambient light",
	.type = DRIVER_TYPE_LIGHT,
	.discover = camera_light_discover,
	.open = camera_light_open,
	.set_polling = camera_light_set_polling,
	.close = camera_light_close,
};
