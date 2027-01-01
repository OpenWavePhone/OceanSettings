/* mock_connectivity.c PROGRAM: starts connectivity-backend-tests with a D-Bus of its own and a pretend connectivityd on it. The
   pretend one has three Bluetooth devices: the second can't be paired, and the third can't be connected. */
#include <gio/gio.h>
#include <string.h>

typedef struct { gboolean gone, paired, connected; char *alias; } Device;
static Device devices[3];
static gboolean bluetooth = TRUE, roaming;
static const char *mobile_state = "Off";
static char *access_point, *user;
static GPtrArray *operations; /* "METHOD VALUES" */

static char *device_path(int index) { return g_strdup_printf("/org/bluez/hci0/dev_0%d_02_03_04_05_06", index + 1); }

static int device_index(const char *path)
{
    for (int i = 0; i < 3; i++) {
        g_autofree char *other = device_path(i);
        if (!strcmp(path, other)) return i;
    }
    return -1;
}

static GVariant *state(void)
{
    GVariantBuilder builder;
    g_variant_builder_init(&builder, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&builder, "{sv}", "bluetoothAdapterAvailable", g_variant_new_boolean(TRUE));
    g_variant_builder_add(&builder, "{sv}", "bluetoothEnabled", g_variant_new_boolean(bluetooth));
    g_variant_builder_add(&builder, "{sv}", "cellularModemAvailable", g_variant_new_boolean(TRUE));
    g_variant_builder_add(&builder, "{sv}", "cellularSimPresent", g_variant_new_boolean(TRUE));
    g_variant_builder_add(&builder, "{sv}", "cellularStrength", g_variant_new_uint32(80));
    g_variant_builder_add(&builder, "{sv}", "cellularOperator", g_variant_new_string("OpenTel"));
    g_variant_builder_add(&builder, "{sv}", "primaryConnection", g_variant_new_string(strcmp(mobile_state, "Connected") ? "" : "cellular"));
    g_variant_builder_add(&builder, "{sv}", "mobileDataState", g_variant_new_string(mobile_state));
    g_variant_builder_add(&builder, "{sv}", "mobileDataRoaming", g_variant_new_boolean(roaming));
    return g_variant_new("(a{sv})", &builder);
}

static GVariant *device_list(void)
{
    GVariantBuilder builder;
    g_variant_builder_init(&builder, G_VARIANT_TYPE("aa{sv}"));
    for (int i = 0; i < 3; i++) {
        g_autofree char *path = device_path(i);
        if (devices[i].gone) continue;
        g_variant_builder_open(&builder, G_VARIANT_TYPE("a{sv}"));
        g_variant_builder_add(&builder, "{sv}", "path", g_variant_new_object_path(path));
        g_variant_builder_add(&builder, "{sv}", "name", g_variant_new_printf("Device %d", i + 1));
        g_variant_builder_add(&builder, "{sv}", "address", g_variant_new_printf("0%d:02:03:04:05:06", i + 1));
        g_variant_builder_add(&builder, "{sv}", "paired", g_variant_new_boolean(devices[i].paired));
        g_variant_builder_add(&builder, "{sv}", "connected", g_variant_new_boolean(devices[i].connected));
        if (devices[i].alias) g_variant_builder_add(&builder, "{sv}", "alias", g_variant_new_string(devices[i].alias));
        g_variant_builder_close(&builder);
    }
    return g_variant_new("(aa{sv})", &builder);
}

static void refuse(GDBusMethodInvocation *call, const char *text)
{
    g_dbus_method_invocation_return_dbus_error(call, "org.openwave.Connectivity.OperationFailed", text);
}

/* Pairing takes a moment, so that the program can ask for something else meanwhile. */
static gboolean paired(gpointer data)
{
    GDBusMethodInvocation *call = data;
    const char *path;
    g_variant_get_child(g_dbus_method_invocation_get_parameters(call), 0, "&o", &path);
    int index = device_index(path);
    if (index == 1) refuse(call, "Pair rejected");
    else {
        devices[index].paired = TRUE;
        g_dbus_method_invocation_return_value(call, NULL);
    }
    return G_SOURCE_REMOVE;
}

static void for_device(const char *method, GVariant *values, GDBusMethodInvocation *call)
{
    const char *path;
    g_variant_get_child(values, 0, "&o", &path);
    int index = device_index(path);
    if (index < 0 || devices[index].gone) {
        refuse(call, "No such device");
        return;
    }
    Device *device = &devices[index];
    if (!strcmp(method, "PairDevice")) {
        g_timeout_add(100, paired, call);
        return;
    }
    if (!strcmp(method, "ConnectDevice") && index == 2) {
        refuse(call, "Connection rejected");
        return;
    }
    if (!strcmp(method, "ConnectDevice")) device->connected = TRUE;
    else if (!strcmp(method, "DisconnectDevice")) device->connected = FALSE;
    else if (!strcmp(method, "RemoveDevice")) device->gone = TRUE;
    else if (!strcmp(method, "SetDeviceAlias")) {
        g_free(device->alias);
        g_variant_get_child(values, 1, "s", &device->alias);
    }
    g_dbus_method_invocation_return_value(call, NULL);
}

static void handle(GDBusConnection *bus, const char *sender, const char *object, const char *interface, const char *method,
                   GVariant *values, GDBusMethodInvocation *call, gpointer data)
{
    (void)bus; (void)sender; (void)object; (void)interface; (void)data;
    g_autofree char *text = g_variant_print(values, FALSE);
    g_ptr_array_add(operations, g_strdup_printf("%s %s", method, text));
    GVariant *result = NULL;
    if (!strcmp(method, "GetState")) result = state();
    else if (!strcmp(method, "ListBluetoothDevices")) result = device_list();
    else if (!strcmp(method, "GetAccessPoint")) result = g_variant_new("(ss)", access_point, user);
    else if (!strcmp(method, "SetBluetoothEnabled")) g_variant_get(values, "(b)", &bluetooth);
    else if (!strcmp(method, "SetMobileDataRoaming")) g_variant_get(values, "(b)", &roaming);
    else if (!strcmp(method, "SetMobileDataEnabled")) {
        gboolean on;
        g_variant_get(values, "(b)", &on);
        mobile_state = !on ? "Off" : *access_point ? "Connected" : "NoAccessPoint";
    } else if (!strcmp(method, "SetAccessPoint")) {
        const char *name, *new_user;
        g_variant_get_child(values, 0, "&s", &name);
        g_variant_get_child(values, 1, "&s", &new_user);
        if (strchr(name, ' ')) {
            g_dbus_method_invocation_return_dbus_error(call, "org.openwave.Connectivity.InvalidArgument", "This access point is not valid");
            return;
        }
        g_free(access_point);
        g_free(user);
        access_point = g_strdup(name);
        user = g_strdup(new_user);
        if (!strcmp(mobile_state, "NoAccessPoint")) mobile_state = "Connected";
    } else {
        for_device(method, values, call);
        return;
    }
    g_dbus_method_invocation_return_value(call, result);
}

static guint asked(const char *operation)
{
    guint count = 0;
    for (guint i = 0; i < operations->len; i++) count += !strcmp(operations->pdata[i], operation);
    return count;
}

static gboolean times(const char *operation, guint least, guint most)
{
    guint count = asked(operation);
    if (count >= least && count <= most) return TRUE;
    g_printerr("connectivityd was asked %u times for: %s\n", count, operation);
    return FALSE;
}

static gboolean expected_operations(void)
{
    gboolean good = times("ConnectDevice ('/org/bluez/hci0/dev_01_02_03_04_05_06',)", 1, 1);
    /* No connection after a failed pairing, and none when Bluetooth was turned off during the second pairing */
    good &= times("ConnectDevice ('/org/bluez/hci0/dev_02_02_03_04_05_06',)", 0, 0);
    good &= times("ConnectDevice ('/org/bluez/hci0/dev_03_02_03_04_05_06',)", 1, 1);
    good &= times("SetDeviceAlias ('/org/bluez/hci0/dev_01_02_03_04_05_06', 'My headphones')", 1, G_MAXUINT);
    good &= times("SetAccessPoint ('internet', 'me', 'secret')", 1, G_MAXUINT);
    return good;
}

static void ended(GObject *program, GAsyncResult *result, gpointer data)
{
    int *code = data;
    g_subprocess_wait_finish(G_SUBPROCESS(program), result, NULL);
    *code = g_subprocess_get_if_exited(G_SUBPROCESS(program)) ? g_subprocess_get_exit_status(G_SUBPROCESS(program)) : 1;
}

static gboolean too_long(gpointer program)
{
    g_printerr("The program didn't end within 30 seconds.\n");
    g_subprocess_force_exit(program);
    return G_SOURCE_REMOVE;
}

int main(int argc, char **argv)
{
    static const GDBusInterfaceVTable table = {.method_call = handle};
    g_autoptr(GError) error = NULL;
    g_autofree char *xml = NULL;
    if (argc != 2) {
        g_printerr("usage: mock-connectivity PROGRAM\n");
        return 2;
    }
    operations = g_ptr_array_new_with_free_func(g_free);
    access_point = g_strdup("");
    user = g_strdup("");
    GTestDBus *daemon = g_test_dbus_new(G_TEST_DBUS_NONE);
    g_test_dbus_up(daemon);
    const char *address = g_test_dbus_get_bus_address(daemon);
    g_setenv("DBUS_SYSTEM_BUS_ADDRESS", address, TRUE);
    int code = -1;
    g_autoptr(GDBusNodeInfo) node = NULL;
    g_autoptr(GVariant) name = NULL;
    g_autoptr(GSubprocess) program = NULL;
    GDBusConnection *bus = g_dbus_connection_new_for_address_sync(address, G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT
        | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION, NULL, NULL, &error);
    if (bus && g_file_get_contents(OPENWAVE_DBUS_INTERFACE_DIR "/org.openwave.Connectivity1.xml", &xml, NULL, &error)
        && (node = g_dbus_node_info_new_for_xml(xml, &error))
        && g_dbus_connection_register_object(bus, "/org/openwave/Connectivity", node->interfaces[0], &table, NULL, NULL, &error)
        && (name = g_dbus_connection_call_sync(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
            g_variant_new("(su)", "org.openwave.Connectivity", 0), NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL, &error))
        && (program = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, &error, argv[1], NULL))) {
        g_timeout_add_seconds(30, too_long, program);
        g_subprocess_wait_async(program, NULL, ended, &code);
        while (code < 0) g_main_context_iteration(NULL, TRUE);
        if (!expected_operations() && !code) code = 1;
        if (!code) g_print("PASS: connectivityd was asked for the right things\n");
    } else {
        g_printerr("mock-connectivity: %s\n", error->message);
        code = 1;
    }
    if (bus) g_dbus_connection_close_sync(bus, NULL, NULL);
    g_test_dbus_stop(daemon);
    return code;
}
