/****************************************************************************
**
** SPDX-License-Identifier: BSD-2-Clause-Patent
**
** SPDX-FileCopyrightText: Copyright (c) 2024 SoftAtHome
**
** Redistribution and use in source and binary forms, with or
** without modification, are permitted provided that the following
** conditions are met:
**
** 1. Redistributions of source code must retain the above copyright
** notice, this list of conditions and the following disclaimer.
**
** 2. Redistributions in binary form must reproduce the above
** copyright notice, this list of conditions and the following
** disclaimer in the documentation and/or other materials provided
** with the distribution.
**
** Subject to the terms and conditions of this license, each
** copyright holder and contributor hereby grants to those receiving
** rights under this license a perpetual, worldwide, non-exclusive,
** no-charge, royalty-free, irrevocable (except for failure to
** satisfy the conditions of this license) patent license to make,
** have made, use, offer to sell, sell, import, and otherwise
** transfer this software, where such license applies only to those
** patent claims, already acquired or hereafter acquired, licensable
** by such copyright holder or contributor that are necessarily
** infringed by:
**
** (a) their Contribution(s) (the licensed copyrights of copyright
** holders and non-copyrightable additions of contributors, in
** source or binary form) alone; or
**
** (b) combination of their Contribution(s) with the work of
** authorship to which such Contribution(s) was added by such
** copyright holder or contributor, if, at the time the Contribution
** is added, such addition causes such combination to be necessarily
** infringed. The patent license shall not apply to any other
** combinations which include the Contribution.
**
** Except as expressly stated above, no rights or licenses from any
** copyright holder or contributor is granted under this license,
** whether expressly, by implication, estoppel or otherwise.
**
** DISCLAIMER
**
** THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
** CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
** INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
** MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
** DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR
** CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
** SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
** LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
** USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
** AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
** LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
** ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
** POSSIBILITY OF SUCH DAMAGE.
**
****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <debug/sahtrace.h>
#include <debug/sahtrace_macros.h>

#include "mod_cellular-libmm.h"

#include <glib.h>
#include <gio/gio.h>

#include <libmm-glib.h>

#define ME "libmm"

static amxc_llist_t* libmm_cell_ifaces = NULL;

/* Context */
typedef struct {
    GDBusConnection* connection;
    MMManager* manager;
    GCancellable* cancellable;
    MMObject* object;
    MMModem* modem;
    MMModem3gpp* modem_3gpp;
    MMModemCdma* modem_cdma;
    MMModemSignal* modem_signal;
} Context;
static Context* ctx;

typedef struct {
    MMManager* manager;
    MMObject* object;
    GCancellable* cancellable;
    MMSim* sim;
} SIMContext;
static SIMContext* sim_ctx;

typedef struct {
    MMManager* manager;
    MMObject* object;
    GCancellable* cancellable;
    MMBearer* bearer;
} BearerContext;
static BearerContext* bearer_ctx;

typedef struct {
    MMManager* manager;
    GCancellable* cancellable;
    MMObject* object;
    MMModemSimple* modem_simple;
} SimpleContext;
static SimpleContext* simple_ctx;

static void
libmm_modem_capability_build_string_from_mask (char* str, MMModemCapability mask) {

    if(mask & MM_MODEM_CAPABILITY_CDMA_EVDO) {
        strcat(str, "CDMA2000HRPD,");
    }

    if(mask & MM_MODEM_CAPABILITY_GSM_UMTS) {
        strcat(str, "UMTS,");
    }

    if(mask & MM_MODEM_CAPABILITY_LTE) {
        strcat(str, "LTE,");
    }

    if(mask & MM_MODEM_CAPABILITY_5GNR) {
        strcat(str, "NR,");
    }
}

static void
libmm_common_build_capabilities_string (char* str, const MMModemCapability* capabilities,
                                        guint n_capabilities) {
    guint i;

    str[0] = '\0';

    if(!capabilities || !n_capabilities) {
        return;
    }

    for(i = 0; i < n_capabilities; i++) {
        libmm_modem_capability_build_string_from_mask(str, capabilities[i]);
    }

    if(strlen(str) > 0) {
        str[strlen(str) - 1] = '\0';
    }
}

static void
libmm_modem_preferred_mode_build_string (char* str, MMModemMode preferred_mode, MMModemCapability capability_mask) {

    str[0] = '\0';

    if(!capability_mask) {
        strcpy(str, "Auto");
        return;
    }

    switch(preferred_mode) {
    case MM_MODEM_MODE_2G:
        if(capability_mask & MM_MODEM_CAPABILITY_GSM_UMTS) {
            strcpy(str, "EDGE");
        }
        break;
    case MM_MODEM_MODE_3G:
        if(capability_mask & MM_MODEM_CAPABILITY_GSM_UMTS) {
            strcpy(str, "UMTS");
        } else if(capability_mask & MM_MODEM_CAPABILITY_CDMA_EVDO) {
            strcpy(str, "CDMA2000OneX");
        }
        break;
    case MM_MODEM_MODE_4G:
        if(capability_mask & MM_MODEM_CAPABILITY_LTE) {
            strcpy(str, "LTE");
        }
        break;
    case MM_MODEM_MODE_5G:
        if(capability_mask & MM_MODEM_CAPABILITY_5GNR) {
            strcpy(str, "NR");
        }
        break;
    default:
        strcpy(str, "Auto");
        break;
    }
}

static void libmm_access_technology_build_csv_string_from_mask(char* str, MMModemAccessTechnology mask) {

    str[0] = '\0';

    if(mask & MM_MODEM_ACCESS_TECHNOLOGY_GPRS) {
        strcat(str, "GPRS,");
    }

    if(mask & MM_MODEM_ACCESS_TECHNOLOGY_EDGE) {
        strcat(str, "EDGE,");
    }

    if(mask & MM_MODEM_ACCESS_TECHNOLOGY_UMTS) {
        strcat(str, "UMTS,");
    }

    if((mask & MM_MODEM_ACCESS_TECHNOLOGY_HSDPA) ||
       (mask & MM_MODEM_ACCESS_TECHNOLOGY_HSUPA) ||
       (mask & MM_MODEM_ACCESS_TECHNOLOGY_HSPA) ||
       (mask & MM_MODEM_ACCESS_TECHNOLOGY_HSPA_PLUS)) {
        strcat(str, "UMTSHSPA,");
    }

    if(mask & MM_MODEM_ACCESS_TECHNOLOGY_1XRTT) {
        strcat(str, "CDMA2000OneX,");
    }

    if((mask & MM_MODEM_ACCESS_TECHNOLOGY_EVDO0) ||
       (mask & MM_MODEM_ACCESS_TECHNOLOGY_EVDOA) ||
       (mask & MM_MODEM_ACCESS_TECHNOLOGY_EVDOB)) {
        strcat(str, "CDMA2000HRPD,");
    }

    if((mask & MM_MODEM_ACCESS_TECHNOLOGY_LTE) ||
       (mask & MM_MODEM_ACCESS_TECHNOLOGY_LTE_CAT_M) ||
       (mask & MM_MODEM_ACCESS_TECHNOLOGY_LTE_NB_IOT)) {
        strcat(str, "LTE,");
    }

    if(mask & MM_MODEM_ACCESS_TECHNOLOGY_5GNR) {
        strcat(str, "NR,");
    }

    if(strlen(str) > 0) {
        str[strlen(str) - 1] = '\0';
    }
}

static MMObject*
locate_modem(MMManager* manager,
             const gchar* modem_path) {
    GList* modems;
    GList* elem;
    MMObject* result = NULL;

    when_null_trace(manager, exit, ERROR, "Passed manager is NULL");
    when_null_trace(modem_path, exit, ERROR, "Passed modem path is NULL");

    modems = g_dbus_object_manager_get_objects(G_DBUS_OBJECT_MANAGER(manager));
    elem = modems;
    while(elem) {
        MMObject* obj;
        MMModem* modem;

        obj = MM_OBJECT(elem->data);
        modem = mm_object_get_modem(obj);
        if(!modem) {
            continue;
        }

        SAH_TRACEZ_INFO(ME, "Comparing with modem %s", mm_object_get_path(obj));
        if(g_str_equal(mm_object_get_path(obj), modem_path)) {
            result = g_object_ref(obj);
            break;
        }
        elem = g_list_next(elem);
    }
    g_list_free_full(modems, g_object_unref);

    SAH_TRACEZ_INFO(ME, "Modem is %sfound at %s", result ? "" : "not ", modem_path);

exit:
    return result;
}

static MMManager*
mm_get_manager_sync(GDBusConnection* connection) {
    MMManager* manager;
    GError* error = NULL;

    manager = mm_manager_new_sync(connection,
                                  G_DBUS_OBJECT_MANAGER_CLIENT_FLAGS_DO_NOT_AUTO_START,
                                  NULL,
                                  &error);
    when_null_trace(manager, exit, ERROR, "error: couldn't create manager: %s",
                    error ? error->message : "unknown error");
exit:
    return manager;
}

static MMObject*
mm_get_modem_sync (GDBusConnection* connection,
                   const gchar* modem_path,
                   MMManager** o_manager) {
    MMManager* manager;
    MMObject* modem;

    manager = mm_get_manager_sync(connection);
    modem = locate_modem(manager, modem_path);

    if(o_manager) {
        *o_manager = manager;
    } else {
        g_object_unref(manager);
    }

    return modem;
}

static MMSim*
mm_get_sim_sync (GDBusConnection* connection,
                 const gchar* sim_path,
                 MMManager** o_manager,
                 MMObject** o_object) {
    MMManager* manager;
    GList* modems;
    GList* elem;
    MMSim* result = NULL;

    when_null_trace(sim_path, exit, ERROR, "Passed sim path is NULL");

    manager = mm_get_manager_sync(connection);
    modems = g_dbus_object_manager_get_objects(G_DBUS_OBJECT_MANAGER(manager));

    when_null_trace(modems, exit, ERROR, "error: couldn't find SIM at '%s': 'no modems found'", sim_path);

    elem = modems;
    while(elem) {
        GError* error = NULL;
        MMObject* obj;
        MMModem* modem;

        obj = MM_OBJECT(elem->data);
        modem = mm_object_get_modem(obj);

        SAH_TRACEZ_INFO(ME, "Comparing with SIM %s in modem %s", mm_modem_get_sim_path(modem), mm_object_get_path(obj));
        if(g_str_equal(sim_path, mm_modem_get_sim_path(modem))) {
            result = mm_modem_get_sim_sync(modem, NULL, &error);
            when_failed_trace(error, exit, ERROR, "error: couldn't get SIM '%s' in modem '%s': '%s'",
                              sim_path, mm_modem_get_path(modem), error->message);

            if(result && o_object) {
                *o_object = g_object_ref(obj);
            }
        }

        g_object_unref(modem);
        elem = g_list_next(elem);
    }

    when_null_trace(result, exit, ERROR, "couldn't find SIM");

exit:
    g_list_free_full(modems, g_object_unref);

    if(o_manager) {
        *o_manager = manager;
    } else {
        g_object_unref(manager);
    }

    return result;
}

static MMBearer*
locate_bearer_in_list (GList* list,
                       const gchar* bearer_path) {
    GList* elem = list;

    while(elem) {
        MMBearer* bearer = MM_BEARER(elem->data);

        if(g_str_equal(mm_bearer_get_path(bearer), bearer_path)) {
            SAH_TRACEZ_INFO(ME, "Bearer found at '%s'", bearer_path);
            return g_object_ref(bearer);
        }
        elem = g_list_next(elem);
    }

    return NULL;
}

static MMBearer*
mm_get_bearer_sync (GDBusConnection* connection,
                    const gchar* bearer_path,
                    MMManager** o_manager,
                    MMObject** o_object) {
    MMManager* manager;
    GList* modems;
    GList* elem;
    MMBearer* result = NULL;

    manager = mm_get_manager_sync(connection);
    modems = g_dbus_object_manager_get_objects(G_DBUS_OBJECT_MANAGER(manager));

    when_null_trace(modems, exit, ERROR, "error: couldn't find bearer at '%s': 'no modems found'", bearer_path);

    elem = modems;
    while(elem) {
        GError* error = NULL;
        MMObject* obj;
        MMModem* modem;
        MMModem3gpp* modem3gpp;

        obj = MM_OBJECT(elem->data);
        modem = mm_object_get_modem(obj);
        modem3gpp = mm_object_get_modem_3gpp(obj);

        /* Skip not yet initialized modems */
        if(mm_modem_get_state(modem) < MM_MODEM_STATE_DISABLED) {
            SAH_TRACEZ_INFO(ME, "Modem %s is not yet initialized - skip", mm_object_get_path(obj));
            goto next;
        }

        if(modem3gpp && !g_strcmp0(mm_modem_3gpp_get_initial_eps_bearer_path(modem3gpp), bearer_path)) {
            result = mm_modem_3gpp_get_initial_eps_bearer_sync(modem3gpp, NULL, &error);
            when_null_trace(result, exit, ERROR, "error: couldn't get initial EPS bearer object at '%s': '%s'",
                            mm_modem_get_path(modem),
                            error->message);
        } else {
            GList* bearers;

            bearers = mm_modem_list_bearers_sync(modem, NULL, &error);
            when_failed_trace(error, exit, ERROR, "error: couldn't list bearers at '%s': '%s'",
                              mm_modem_get_path(modem), error->message);

            result = locate_bearer_in_list(bearers, bearer_path);
            g_list_free_full(bearers, g_object_unref);
        }

        if(result && o_object) {
            *o_object = g_object_ref(obj);
        }

next:
        g_clear_object(&modem);
        g_clear_object(&modem3gpp);

        elem = g_list_next(elem);
    }

    when_null_trace(result, exit, ERROR, "couldn't find bearer at '%s': 'not found in any modem'\n", bearer_path)

    exit :
    g_list_free_full(modems, g_object_unref);

    if(o_manager) {
        *o_manager = manager;
    } else {
        g_object_unref(manager);
    }

    return result;
}

static void
mm_modem_simple_run_sync (GDBusConnection* connection, const gchar* modem_path, MMSimpleConnectProperties* properties, gboolean connect_flag) {
    GError* error = NULL;

    /* Initialize context */
    simple_ctx = g_new0(SimpleContext, 1);
    simple_ctx->object = mm_get_modem_sync(connection, modem_path, &simple_ctx->manager);

    SAH_TRACEZ_INFO(ME, "Synchronously %sconnecting all bearers in the modem...", connect_flag ? "" : "dis");
    simple_ctx->modem_simple = mm_object_get_modem_simple(simple_ctx->object);

    if(connect_flag) {


        mm_modem_simple_connect_sync(simple_ctx->modem_simple,
                                     properties,
                                     simple_ctx->cancellable,
                                     &error);
        return;

    } else {
        mm_modem_simple_disconnect_sync(simple_ctx->modem_simple,
                                        NULL,
                                        NULL,
                                        &error);
        SAH_TRACEZ_INFO(ME, "Disconnect status error message:%s", error ? error->message : "unkwnown");
    }
}

static inline uint8_t get_octet(uint32_t val, uint32_t index) {
    int shift = (index - 1) * 8;
    int mask = 0xff << shift;
    return (val & mask) >> shift;
}

static char* ipv4addr_from_prefixlen_to_netmask(const uint prefixlen) {
    SAH_TRACEZ_IN(ME);
    uint32_t netmask_hex = 0xffffffff;
    amxc_string_t netmask;
    char* ret = NULL;

    when_false(prefixlen < 33, failure);
    when_failed(amxc_string_init(&netmask, 0), failure);

    netmask_hex = 0xffffffff << (32 - prefixlen);

    amxc_string_setf(&netmask, "%d.%d.%d.%d",
                     get_octet(netmask_hex, 4),
                     get_octet(netmask_hex, 3),
                     get_octet(netmask_hex, 2),
                     get_octet(netmask_hex, 1));

    ret = amxc_string_take_buffer(&netmask);
    amxc_string_clean(&netmask);

failure:
    SAH_TRACEZ_OUT(ME);
    SAH_TRACEZ_INFO(ME, "ipv4_netmask:%s", ret);
    return ret;
}

static bool
libmm_fetch_bearer_info_sync(const gchar* bearer_path, libmm_cell_bearer_t* cell_bearer) {
    bool rc = false;
    GDBusConnection* connection;
    GError* error = NULL;
    g_autoptr(MMBearerIpConfig)   ipv4_config = NULL;

    when_null_trace(cell_bearer, exit, ERROR, "interface can not be null, invalid argument");
    when_str_empty(bearer_path, exit);

    SAH_TRACEZ_INFO(ME, "Fetching info for bearer name: %s", bearer_path);

    /* Setup dbus connection to use */
    connection = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);

    when_null_trace(connection, exit, ERROR, "Couldn't get dbus: %s", error ? error->message : "unknown error");

    /* Initialize context */
    bearer_ctx = g_new0(BearerContext, 1);

    bearer_ctx->bearer = mm_get_bearer_sync(connection,
                                            bearer_path,
                                            &bearer_ctx->manager,
                                            &bearer_ctx->object);

    when_null_trace(bearer_ctx->bearer, clean, NOTICE, "Bearer %s doesn't (yet?) exist", bearer_path);

    ipv4_config = mm_bearer_get_ipv4_config(bearer_ctx->bearer);
    if(ipv4_config) {
        const gchar* method = NULL;
        const gchar** dns = NULL;
        guint prefixlen;
        gchar** dns_array_string = NULL;
        gchar* dns_string = NULL;
        method = mm_bearer_ip_method_get_string(mm_bearer_ip_config_get_method(ipv4_config));
        SAH_TRACEZ_INFO(ME, "BEARER_IPV4_CONFIG_METHOD:%s", method);
        if(mm_bearer_ip_config_get_method(ipv4_config) != MM_BEARER_IP_METHOD_UNKNOWN) {
            strcpy(cell_bearer->ipv4_addr, mm_bearer_ip_config_get_address(ipv4_config));
            prefixlen = mm_bearer_ip_config_get_prefix(ipv4_config);
            strcpy(cell_bearer->ipv4_subnetmask, ipv4addr_from_prefixlen_to_netmask(prefixlen));
            dns = mm_bearer_ip_config_get_dns(ipv4_config);
            dns_array_string = g_strdupv((gchar**) dns);
            dns_string = g_strjoinv(",", dns_array_string);
            strcpy(cell_bearer->dns_servers, dns_string);
            g_strfreev(dns_array_string);
            g_free(dns_string);
        }

    }

clean:
    g_object_unref(connection);

    rc = true;

exit:
    return rc;
}


static bool
libmm_fetch_usim_info_sync(const gchar* sim_path, libmm_cell_usim_t* cell_usim) {
    bool rc = false;
    GDBusConnection* connection;
    GError* error = NULL;

    when_null_trace(cell_usim, exit, ERROR, "interface can not be null, invalid argument");
    when_str_empty(sim_path, exit);

    SAH_TRACEZ_INFO(ME, "Fetching info for sim name: %s", sim_path);

    /* Setup dbus connection to use */
    connection = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);

    when_null_trace(connection, exit, ERROR, "Couldn't get dbus: %s", error ? error->message : "unknown error");

    /* Initialize context */
    sim_ctx = g_new0(SIMContext, 1);

    sim_ctx->sim = mm_get_sim_sync(connection,
                                   sim_path,
                                   &sim_ctx->manager,
                                   &sim_ctx->object);

    when_null_trace(sim_ctx->sim, clean, NOTICE, "No SIM available");

    strcpy(cell_usim->status, mm_sim_get_active(sim_ctx->sim) ? "Valid" : "None");
    strcpy(cell_usim->imsi, mm_sim_get_imsi(sim_ctx->sim));
    strcpy(cell_usim->iccid, mm_sim_get_identifier(sim_ctx->sim));

    // TODO: Some mix between iface/sim info
    // strcpy(cell_usim->network_in_use, mm_sim_get_operator_name(sim_ctx->sim));

clean:
    g_object_unref(connection);

    rc = true;

exit:
    return rc;
}

static bool
libmm_fetch_modem_info_sync(const gchar* modem_path, libmm_cell_iface_t* cell_iface) {
    bool rc = false;
    GDBusConnection* connection;
    GError* error = NULL;
    MMModemAccessTechnology access_technology = MM_MODEM_ACCESS_TECHNOLOGY_UNKNOWN;
    MMModemCapability* capabilities = NULL;
    guint n_capabilities = 0;
    MMSignal* signal;
    gdouble signal_value = MM_SIGNAL_UNKNOWN;
    MMModemMode allowed_modes;
    gchar* allowed_modes_string = NULL;
    MMModemMode preferred_mode;
    const gchar* imei = NULL;
    const gchar* operator_name = NULL;
    const gchar* sim_path = NULL;
    gchar** bearer_paths = NULL;
    gchar* bearer_paths_string = NULL;
    gchar** own_numbers = NULL;
    gchar* own_numbers_string = NULL;

    when_null_trace(cell_iface, exit, ERROR, "interface can not be null, invalid argument");
    when_str_empty(modem_path, exit);

    SAH_TRACEZ_INFO(ME, "Fetching info for cell iface: %s", modem_path);

    /* Setup dbus connection to use */
    connection = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);

    when_null_trace(connection, exit, ERROR, "Couldn't get dbus: %s", error ? error->message : "unknown error");

    /* Initialize context */
    ctx = g_new0(Context, 1);
    ctx->object = mm_get_modem_sync(connection,
                                    modem_path,
                                    &ctx->manager);

    when_null_trace(ctx->object, clean, NOTICE, "No modems available");

    ctx->modem = mm_object_get_modem(ctx->object);

    ctx->modem_3gpp = mm_object_get_modem_3gpp(ctx->object);
    ctx->modem_cdma = mm_object_get_modem_cdma(ctx->object);
    ctx->modem_signal = mm_object_get_modem_signal(ctx->object);

    mm_modem_get_supported_capabilities(ctx->modem, &capabilities, &n_capabilities);
    libmm_common_build_capabilities_string(cell_iface->supported_access_tech, capabilities, n_capabilities);
    g_free(capabilities);

    own_numbers = mm_modem_dup_own_numbers(ctx->modem);
    own_numbers_string = g_strjoinv(",", own_numbers);

    if(mm_modem_get_current_modes(ctx->modem, &allowed_modes, &preferred_mode)) {
        allowed_modes_string = mm_modem_mode_build_string_from_mask(allowed_modes);
        libmm_modem_preferred_mode_build_string(cell_iface->preferred_access_tech, preferred_mode, mm_modem_get_current_capabilities(ctx->modem));
    }

    access_technology = mm_modem_get_access_technologies(ctx->modem);
    libmm_access_technology_build_csv_string_from_mask(cell_iface->current_access_tech, access_technology);

    if(ctx->modem_3gpp) {
        imei = mm_modem_3gpp_get_imei(ctx->modem_3gpp);
        operator_name = mm_modem_3gpp_get_operator_name(ctx->modem_3gpp);
    }

    if(MM_MODEM_STATE_CONNECTED == mm_modem_get_state(ctx->modem)) {
        strcpy(cell_iface->status, "Up");
    } else {
        strcpy(cell_iface->status, "Down");
    }

    operator_name != NULL ? strcpy(cell_iface->network_in_use, operator_name) :
    strcpy(cell_iface->network_in_use, "");

    imei != NULL ? strcpy(cell_iface->imei, imei) : strcpy(cell_iface->imei, "");

    own_numbers_string != NULL ? strcpy(cell_iface->usim.msisdn, own_numbers_string) : strcpy(cell_iface->usim.msisdn, "");

    cell_iface->signal_quality_polling_rate = mm_modem_signal_get_rate(ctx->modem_signal);

    switch(access_technology) {
    case MM_MODEM_ACCESS_TECHNOLOGY_POTS:
    case MM_MODEM_ACCESS_TECHNOLOGY_GSM:
    case MM_MODEM_ACCESS_TECHNOLOGY_GSM_COMPACT:
    case MM_MODEM_ACCESS_TECHNOLOGY_GPRS:
    case MM_MODEM_ACCESS_TECHNOLOGY_EDGE:
        signal = mm_modem_signal_peek_gsm(ctx->modem_signal);
        if(signal) {
            signal_value = mm_signal_get_rssi(signal);
            cell_iface->rssi = (signal_value == MM_SIGNAL_UNKNOWN) ? RSSI_GSM_LOWER_LIMIT_LEVEL : (int32_t) signal_value;
        } else {
            cell_iface->rssi = RSSI_GSM_LOWER_LIMIT_LEVEL;
        }
        break;

    case MM_MODEM_ACCESS_TECHNOLOGY_UMTS:
    case MM_MODEM_ACCESS_TECHNOLOGY_HSDPA:
    case MM_MODEM_ACCESS_TECHNOLOGY_HSUPA:
    case MM_MODEM_ACCESS_TECHNOLOGY_HSPA:
    case MM_MODEM_ACCESS_TECHNOLOGY_HSPA_PLUS:
    case MM_MODEM_ACCESS_TECHNOLOGY_1XRTT:
        signal = mm_modem_signal_peek_umts(ctx->modem_signal);
        if(signal) {
            signal_value = mm_signal_get_rssi(signal);
            cell_iface->rssi = (signal_value == MM_SIGNAL_UNKNOWN) ? RSSI_UMTS_LOWER_LIMIT_LEVEL : (int32_t) signal_value;
        } else {
            cell_iface->rssi = RSSI_UMTS_LOWER_LIMIT_LEVEL;
        }
        break;

    case MM_MODEM_ACCESS_TECHNOLOGY_EVDO0:
    case MM_MODEM_ACCESS_TECHNOLOGY_EVDOA:
    case MM_MODEM_ACCESS_TECHNOLOGY_EVDOB:
        signal = mm_modem_signal_peek_evdo(ctx->modem_signal);
        if(signal) {
            signal_value = mm_signal_get_rssi(signal);
            cell_iface->rssi = (signal_value == MM_SIGNAL_UNKNOWN) ? RSSI_UMTS_LOWER_LIMIT_LEVEL : (int32_t) signal_value;
        } else {
            cell_iface->rssi = RSSI_UMTS_LOWER_LIMIT_LEVEL;
        }
        break;

    case MM_MODEM_ACCESS_TECHNOLOGY_LTE:
    case MM_MODEM_ACCESS_TECHNOLOGY_LTE_CAT_M:
    case MM_MODEM_ACCESS_TECHNOLOGY_LTE_NB_IOT:
        signal = mm_modem_signal_peek_lte(ctx->modem_signal);
        if(signal) {
            signal_value = mm_signal_get_rssi(signal);
            SAH_TRACEZ_INFO(ME, "lte_rssi:%.2lf", signal_value);
            cell_iface->rssi = (signal_value == MM_SIGNAL_UNKNOWN) ? RSSI_LTE_LOWER_LIMIT_LEVEL : (int32_t) signal_value;
            signal_value = mm_signal_get_rsrp(signal);
            SAH_TRACEZ_INFO(ME, "lte_rsrp:%.2lf", signal_value);
            cell_iface->rsrp = (signal_value == MM_SIGNAL_UNKNOWN) ? RSRP_LTE_LOWER_LIMIT_LEVEL : (int32_t) signal_value;
            signal_value = mm_signal_get_rsrq(signal);
            SAH_TRACEZ_INFO(ME, "lte_rsrq:%.2lf", signal_value);
            cell_iface->rsrq = (signal_value == MM_SIGNAL_UNKNOWN) ? RSRQ_LTE_LOWER_LIMIT_LEVEL : (int32_t) signal_value;
        } else {
            SAH_TRACEZ_INFO(ME, "lte: Signal is NULL");
            cell_iface->rssi = RSSI_LTE_LOWER_LIMIT_LEVEL;
            cell_iface->rsrp = RSRP_LTE_LOWER_LIMIT_LEVEL;
            cell_iface->rsrq = RSRQ_LTE_LOWER_LIMIT_LEVEL;
        }
        break;

    case MM_MODEM_ACCESS_TECHNOLOGY_5GNR:
        signal = mm_modem_signal_peek_nr5g(ctx->modem_signal);
        if(signal) {
            signal_value = mm_signal_get_rssi(signal);
            cell_iface->rssi = (signal_value == MM_SIGNAL_UNKNOWN) ? RSSI_5GNR_LOWER_LIMIT_LEVEL : (int32_t) signal_value;
            signal_value = mm_signal_get_rsrp(signal);
            cell_iface->rsrp = (signal_value == MM_SIGNAL_UNKNOWN) ? RSRP_5GNR_LOWER_LIMIT_LEVEL : (int32_t) signal_value;
            signal_value = mm_signal_get_rsrq(signal);
            cell_iface->rsrq = (signal_value == MM_SIGNAL_UNKNOWN) ? RSRQ_5GNR_LOWER_LIMIT_LEVEL : (int32_t) signal_value;
        } else {
            cell_iface->rssi = RSSI_5GNR_LOWER_LIMIT_LEVEL;
            cell_iface->rsrp = RSRP_5GNR_LOWER_LIMIT_LEVEL;
            cell_iface->rsrq = RSRQ_5GNR_LOWER_LIMIT_LEVEL;
        }
        break;

    default:
        cell_iface->rssi = RSSI_GSM_LOWER_LIMIT_LEVEL;
        break;
    }

    cell_iface->upstream_max_bitrate = 50000;
    cell_iface->downstream_max_bitrate = 100000;

    sim_path = mm_modem_get_sim_path(ctx->modem);
    SAH_TRACEZ_INFO(ME, "sim_path:%s", sim_path ? sim_path : "");
    bearer_paths = mm_modem_dup_bearer_paths(ctx->modem);
    bearer_paths_string = g_strjoinv(",", bearer_paths);
    SAH_TRACEZ_INFO(ME, "bearer_paths:%s", bearer_paths_string ? bearer_paths_string : "");

    if(g_strcmp0(sim_path, "/") != 0) {
        rc = libmm_fetch_usim_info_sync(sim_path, &cell_iface->usim);
        if(rc) {
            SAH_TRACEZ_INFO(ME, "sim_path:%s is OK", sim_path);
            strcpy(cell_iface->usim.name, sim_path);
            if(ctx->modem_3gpp) {
                (mm_modem_3gpp_get_enabled_facility_locks(ctx->modem_3gpp) == MM_MODEM_3GPP_FACILITY_NONE) ?
                strcpy(cell_iface->usim.pin_check, "Off") : strcpy(cell_iface->usim.pin_check, "Reboot");
            }

            if(g_strcmp0(bearer_paths_string, "/") != 0) {
                rc = libmm_fetch_bearer_info_sync(bearer_paths_string, &cell_iface->bearer);
                if(rc) {
                    SAH_TRACEZ_INFO(ME, "bearer_path:%s is OK", bearer_paths_string);
                    strcpy(cell_iface->bearer.name, bearer_paths_string);
                } else {
                    SAH_TRACEZ_INFO(ME, "No bearer with path:%s available", bearer_paths_string);
                }
            }
        } else {
            SAH_TRACEZ_INFO(ME, "No SIM with path:%s available", sim_path);
        }
    }

clean:
    rc = true;

    g_object_unref(connection);

exit:
    g_free(allowed_modes_string);
    g_strfreev(own_numbers);
    g_free(own_numbers_string);
    g_strfreev(bearer_paths);
    g_free(bearer_paths_string);
    return rc;
}


static int init_libmm_cell_iface(libmm_cell_iface_t* cell_iface, const char* name_intf) {
    int rv = -1;

    SAH_TRACEZ_INFO(ME, "initializing libmm cell iface for name: %s", name_intf);
    when_null_trace(cell_iface, exit, ERROR, "interface can not be null, invalid argument");
    when_str_empty(name_intf, exit);

    if(libmm_fetch_modem_info_sync((const gchar* ) name_intf, cell_iface)) {
        strcpy(cell_iface->name, name_intf);
    } else {
        SAH_TRACEZ_ERROR(ME, "Unable to initialize cell interface with name: %s", name_intf);
        goto exit;
    }

    rv = 0;

exit:
    return rv;
}

int libmm_iface_create(UNUSED const char* function_name,
                       amxc_var_t* args,
                       UNUSED amxc_var_t* ret) {
    int retval = -1;
    const char* if_name = NULL;

    when_null_trace(args, exit, ERROR, "Passed args is NULL");

    when_failed_trace((amxc_var_type_of(args) != AMXC_VAR_ID_HTABLE), exit, ERROR,
                      "args is not an htable");
    if_name = GET_CHAR(args, "InternalName");
    when_null_trace(if_name, exit, ERROR, "Passed interface name is NULL");

    SAH_TRACEZ_INFO(ME, "creating libmm cell iface info for name: %s", if_name);

    libmm_cell_iface_t* cell_iface = calloc(1, sizeof(libmm_cell_iface_t));
    when_null_trace(cell_iface, exit, ERROR, "Unable to allocate memory");

    retval = init_libmm_cell_iface(cell_iface, if_name);
    when_failed_trace(retval, clean, ERROR, "Failed to initialize libmm cell interface %s:", if_name);

    amxc_llist_append(libmm_cell_ifaces, &cell_iface->it);

    SAH_TRACEZ_NOTICE(ME, "allocated libmm cell iface for %s", if_name);

    retval = 0;

clean:
    if(retval != 0) {
        free(cell_iface);
    }
exit:
    return retval;
}


static void libmm_iface_delete(amxc_llist_it_t* it) {
    libmm_cell_iface_t* cell_iface = amxc_container_of(it, libmm_cell_iface_t, it);
    SAH_TRACEZ_NOTICE(ME, "deallocating libmm cell iface for %s", cell_iface->name);
    free(cell_iface);
}


static libmm_cell_iface_t* find_libmm_cell_iface_by_name(const char* ifname) {
    libmm_cell_iface_t* cell_iface;

    SAH_TRACEZ_INFO(ME, "Searching for %s", ifname);
    amxc_llist_for_each(it, libmm_cell_ifaces) {
        cell_iface = amxc_container_of(it, libmm_cell_iface_t, it);
        SAH_TRACEZ_INFO(ME, "Comparing with %s", cell_iface->name);
        if(!strcmp(cell_iface->name, ifname)) {
            return cell_iface;
        }
    }
    return NULL;
}

int libmm_iface_destroy(UNUSED const char* function_name,
                        amxc_var_t* args,
                        UNUSED amxc_var_t* ret) {
    int retval = -1;
    const char* if_name = NULL;

    when_null_trace(args, exit, ERROR, "Passed args is NULL");

    when_failed_trace((amxc_var_type_of(args) != AMXC_VAR_ID_HTABLE), exit, ERROR,
                      "args is not an htable");
    if_name = GET_CHAR(args, "InternalName");
    when_null_trace(if_name, exit, ERROR, "Passed interface name is NULL");

    SAH_TRACEZ_INFO(ME, "destroy libmm cell iface for name: %s", if_name);

    libmm_cell_iface_t* cell_iface = find_libmm_cell_iface_by_name(if_name);
    when_null_trace(cell_iface, exit, ERROR, "libmm interface is not found");

    SAH_TRACEZ_NOTICE(ME, "%s:Remove from the list and free memory", if_name);
    amxc_llist_it_clean(&cell_iface->it, libmm_iface_delete);

    retval = 0;

exit:
    return retval;
}

int libmm_iface_set(UNUSED const char* function_name,
                    amxc_var_t* args,
                    UNUSED amxc_var_t* ret) {
    GDBusConnection* connection = NULL;
    GError* error = NULL;
    int retval = -1;
    const char* if_name = NULL;
    libmm_cell_iface_t* cell_iface = NULL;

    when_null_trace(args, exit, ERROR, "Passed args is NULL");
    when_failed_trace((amxc_var_type_of(args) != AMXC_VAR_ID_HTABLE), exit, ERROR,
                      "args is not an htable");
    if_name = GET_CHAR(args, "InternalName");
    when_null_trace(if_name, exit, ERROR, "Passed interface name is NULL");

    cell_iface = find_libmm_cell_iface_by_name(if_name);
    when_null_trace(cell_iface, exit, ERROR, "Unable to find a libmm iface by name: %s", if_name);


    /* Setup dbus connection to use */
    connection = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);

    if(!connection) {
        SAH_TRACEZ_ERROR(ME, "error: couldn't get bus: %s\n",
                         error ? error->message : "unknown error");
    }

    if(GET_ARG(args, "Enable")) {
        cell_iface->enable = GET_BOOL(args, "Enable");
        if(cell_iface->enable) {
            MMSimpleConnectProperties* properties;

            properties = mm_simple_connect_properties_new();
            if(properties) {
                SAH_TRACEZ_NOTICE(ME, "Connecting interface: %s APN:%s", cell_iface->name, GET_CHAR(args, "APN"));
                mm_simple_connect_properties_set_apn(properties, GET_CHAR(args, "APN"));
                mm_simple_connect_properties_set_user(properties, GET_CHAR(args, "Username"));
                mm_simple_connect_properties_set_password(properties, GET_CHAR(args, "Password"));
                mm_modem_simple_run_sync(connection, if_name, properties, true);
                strcpy(cell_iface->status, "Up");
            } else {
                SAH_TRACEZ_ERROR(ME, "mm_simple_connect_properties_new returns NULL");
            }
            g_object_unref(properties);
        } else {
            SAH_TRACEZ_NOTICE(ME, "Disconnecting interface: %s", cell_iface->name);
            mm_modem_simple_run_sync(connection, if_name, NULL, false);
            strcpy(cell_iface->status, "Down");
        }
        SAH_TRACEZ_INFO(ME, "Set enable=%d", cell_iface->enable);
    } else if(GET_ARG(args, "X_PRPL-COM_SignalQualityPollingRate")) {
        cell_iface->signal_quality_polling_rate = GET_UINT32(args, "X_PRPL-COM_SignalQualityPollingRate");
        if(ctx && ctx->modem_signal) {
            if(!mm_modem_signal_setup_sync(ctx->modem_signal,
                                           cell_iface->signal_quality_polling_rate,
                                           NULL,
                                           &error)) {
                SAH_TRACEZ_ERROR(ME, "mm_modem_signal_setup_sync: failed with %s", error ? error->message : "unknown error");
            }
        } else {
            SAH_TRACEZ_ERROR(ME, "ctx->modem_signal is not initialized");
        }
        SAH_TRACEZ_INFO(ME, "Set signal_quality_polling_rate=%u", cell_iface->signal_quality_polling_rate);
    } else if(GET_ARG(args, "PreferredAccessTechnology")) {
        strncpy(cell_iface->preferred_access_tech, GET_CHAR(args, "PreferredAccessTechnology"), 128);
        SAH_TRACEZ_INFO(ME, "Set preferred_access_tech=%s", cell_iface->preferred_access_tech);
    } else if(GET_ARG(args, "NetworkRequested")) {
        strncpy(cell_iface->network_requested, GET_CHAR(args, "NetworkRequested"), 65);
        SAH_TRACEZ_INFO(ME, "Set network_requested=%s", cell_iface->network_requested);
    }

    g_object_unref(connection);
    retval = 0;

exit:
    return retval;
}

int libmm_iface_retrieve(UNUSED const char* function_name,
                         amxc_var_t* args,
                         amxc_var_t* ret) {
    int retval = -1;
    const char* if_name = NULL;
    libmm_cell_iface_t* cell_iface = NULL;

    when_null(ret, exit);
    when_null_trace(args, exit, ERROR, "Passed args is NULL");
    when_failed_trace((amxc_var_type_of(args) != AMXC_VAR_ID_HTABLE), exit, ERROR,
                      "args is not an htable");

    if_name = GET_CHAR(args, "InternalName");
    when_null_trace(if_name, exit, ERROR, "Passed interface name is NULL");

    SAH_TRACEZ_INFO(ME, "get data for %s", if_name);
    cell_iface = find_libmm_cell_iface_by_name(if_name);
    when_null_trace(cell_iface, exit, ERROR, "Unable to find a libmm iface by name: %s", if_name);

    libmm_fetch_modem_info_sync((const gchar* ) cell_iface->name, cell_iface);

    amxc_var_set_type(ret, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(bool, ret, "Enable", cell_iface->enable);
    amxc_var_add_key(cstring_t, ret, "Status", cell_iface->status);
    amxc_var_add_key(cstring_t, ret, "IMEI", cell_iface->imei);
    amxc_var_add_key(cstring_t, ret, "SupportedAccessTechnologies", cell_iface->supported_access_tech);
    amxc_var_add_key(cstring_t, ret, "PreferredAccessTechnology", cell_iface->preferred_access_tech);
    amxc_var_add_key(cstring_t, ret, "CurrentAccessTechnology", cell_iface->current_access_tech);
    amxc_var_add_key(cstring_t, ret, "AvailableNetworks", cell_iface->available_networks);
    amxc_var_add_key(cstring_t, ret, "NetworkRequested", cell_iface->network_requested);
    amxc_var_add_key(cstring_t, ret, "NetworkInUse", cell_iface->network_in_use);
    amxc_var_add_key(uint32_t, ret, "X_PRPL-COM_SignalQualityPollingRate", cell_iface->signal_quality_polling_rate);
    amxc_var_add_key(int32_t, ret, "RSSI", cell_iface->rssi);
    amxc_var_add_key(int32_t, ret, "RSRP", cell_iface->rsrp);
    amxc_var_add_key(int32_t, ret, "RSRQ", cell_iface->rsrq);
    amxc_var_add_key(uint32_t, ret, "UpstreamMaxBitRate", cell_iface->upstream_max_bitrate);
    amxc_var_add_key(uint32_t, ret, "DownstreamMaxBitRate", cell_iface->downstream_max_bitrate);

    retval = 0;

exit:
    return retval;
}

static libmm_cell_usim_t* find_libmm_cell_usim_by_name(const char* usim_name) {
    libmm_cell_iface_t* cell_iface;

    SAH_TRACEZ_INFO(ME, "Searching for %s", usim_name);
    amxc_llist_for_each(it, libmm_cell_ifaces) {
        cell_iface = amxc_container_of(it, libmm_cell_iface_t, it);
        SAH_TRACEZ_INFO(ME, "Comparing with %s", cell_iface->usim.name);
        if(!strcmp(cell_iface->usim.name, usim_name)) {
            return &cell_iface->usim;
        }
    }
    return NULL;
}

int libmm_usim_set(UNUSED const char* function_name,
                   amxc_var_t* args,
                   UNUSED amxc_var_t* ret) {
    int retval = -1;
    const char* usim_name = NULL;
    libmm_cell_usim_t* cell_usim = NULL;

    when_null_trace(args, exit, ERROR, "Passed args is NULL");
    when_failed_trace((amxc_var_type_of(args) != AMXC_VAR_ID_HTABLE), exit, ERROR,
                      "args is not an htable");
    usim_name = GET_CHAR(args, "InternalName");
    when_null_trace(usim_name, exit, ERROR, "Passed interface name is NULL");

    cell_usim = find_libmm_cell_usim_by_name(usim_name);
    when_null_trace(cell_usim, exit, ERROR, "Unable to find a libmm usim by name");

    SAH_TRACEZ_INFO(ME, "Setting for USIM %s", cell_usim->name);

    if(GET_ARG(args, "PINCheck")) {
        if(*cell_usim->pin) {
            const char* pin_check_value = GET_CHAR(args, "PINCheck");
            GError* error = NULL;
            SAH_TRACEZ_INFO(ME, "Setting pin_check to %s", pin_check_value);
            if(strcmp(pin_check_value, "Off") == 0) {
                if(mm_sim_disable_pin_sync(sim_ctx->sim, cell_usim->pin, NULL, &error)) {
                    SAH_TRACEZ_NOTICE(ME, "PIN Check is disabled");
                    strcpy(cell_usim->pin_check, pin_check_value);
                    retval = 0;
                } else {
                    SAH_TRACEZ_ERROR(ME, "Failed to disable PIN Check with %s error",
                                     error ? error->message : "unknown");
                }
            } else { // We support only check the PIN with first access after (re)boot
                if(mm_sim_enable_pin_sync(sim_ctx->sim, cell_usim->pin, NULL, &error)) {
                    SAH_TRACEZ_NOTICE(ME, "PIN Check is enabled");
                    strcpy(cell_usim->pin_check, "Reboot");
                    retval = 0;
                } else {
                    SAH_TRACEZ_ERROR(ME, "Failed to enable PIN Check with %s error",
                                     error ? error->message : "unknown");
                }
            }
        } else {
            SAH_TRACEZ_ERROR(ME, "PIN has to be provided to set PINCheck");
        }
    } else if(GET_ARG(args, "PIN")) {
        strncpy(cell_usim->pin, GET_CHAR(args, "PIN"), 5);
        SAH_TRACEZ_INFO(ME, "Provided pin=%s", cell_usim->pin);
        retval = 0;
    }

exit:
    return retval;
}

int libmm_usim_retrieve(UNUSED const char* function_name,
                        amxc_var_t* args,
                        amxc_var_t* ret) {
    int retval = -1;
    const char* usim_name = NULL;
    libmm_cell_usim_t* cell_usim = NULL;

    when_null(ret, exit);
    when_null_trace(args, exit, ERROR, "Passed args is NULL");
    when_failed_trace((amxc_var_type_of(args) != AMXC_VAR_ID_HTABLE), exit, ERROR,
                      "args is not an htable");

    usim_name = GET_CHAR(args, "InternalName");
    when_null_trace(usim_name, exit, ERROR, "Passed usim name is NULL");

    cell_usim = find_libmm_cell_usim_by_name(usim_name);
    when_null_trace(cell_usim, exit, ERROR, "Unable to find a libmm usim by name");

    SAH_TRACEZ_INFO(ME, "get data for %s", cell_usim->name);
    libmm_fetch_usim_info_sync(usim_name, cell_usim);

    amxc_var_set_type(ret, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, ret, "Status", cell_usim->status);
    amxc_var_add_key(cstring_t, ret, "IMSI", cell_usim->imsi);
    amxc_var_add_key(cstring_t, ret, "ICCID", cell_usim->iccid);
    amxc_var_add_key(cstring_t, ret, "MSISDN", cell_usim->msisdn);
    amxc_var_add_key(cstring_t, ret, "PINCheck", cell_usim->pin_check);
    amxc_var_add_key(cstring_t, ret, "PIN", cell_usim->pin);

    retval = 0;

exit:
    return retval;
}

static libmm_cell_bearer_t* find_libmm_cell_bearer_by_name(const char* bearer_name) {
    libmm_cell_iface_t* cell_iface;

    SAH_TRACEZ_INFO(ME, "Searching for %s", bearer_name);
    amxc_llist_for_each(it, libmm_cell_ifaces) {
        cell_iface = amxc_container_of(it, libmm_cell_iface_t, it);
        SAH_TRACEZ_INFO(ME, "Comparing with %s", cell_iface->bearer.name);
        if(!strcmp(cell_iface->bearer.name, bearer_name)) {
            return &cell_iface->bearer;
        }
    }
    return NULL;
}

int libmm_bearer_retrieve(UNUSED const char* function_name,
                          amxc_var_t* args,
                          amxc_var_t* ret) {
    int retval = -1;
    const char* bearer_name = NULL;
    libmm_cell_bearer_t* cell_bearer = NULL;

    when_null(ret, exit);
    when_null_trace(args, exit, ERROR, "Passed args is NULL");
    when_failed_trace((amxc_var_type_of(args) != AMXC_VAR_ID_HTABLE), exit, ERROR,
                      "args is not an htable");

    bearer_name = GET_CHAR(args, "InternalName");
    when_null_trace(bearer_name, exit, ERROR, "Passed bearer name is NULL");

    cell_bearer = find_libmm_cell_bearer_by_name(bearer_name);
    when_null_trace(cell_bearer, exit, ERROR, "Unable to find a libmm bearer by name");

    SAH_TRACEZ_INFO(ME, "get data for %s", cell_bearer->name);
    libmm_fetch_bearer_info_sync(bearer_name, cell_bearer);

    amxc_var_set_type(ret, AMXC_VAR_ID_HTABLE);
    amxc_var_add_key(cstring_t, ret, "IPAddress", cell_bearer->ipv4_addr);
    amxc_var_add_key(cstring_t, ret, "SubnetMask", cell_bearer->ipv4_subnetmask);
    amxc_var_add_key(cstring_t, ret, "DNSServers", cell_bearer->dns_servers);

    retval = 0;

exit:
    return retval;
}

static AMXM_CONSTRUCTOR libmm_module_start(void) {
    amxm_shared_object_t* so = amxm_so_get_current();
    amxm_module_t* mod = NULL;

    amxc_llist_new(&libmm_cell_ifaces);

    amxm_module_register(&mod, so, MOD_CELLULAR_CTRL);
    amxm_module_add_function(mod, "create-cell-iface", libmm_iface_create);
    amxm_module_add_function(mod, "destroy-cell-iface", libmm_iface_destroy);
    amxm_module_add_function(mod, "set-cell-iface-info", libmm_iface_set);
    amxm_module_add_function(mod, "retrieve-cell-iface-info", libmm_iface_retrieve);
    amxm_module_add_function(mod, "set-cell-usim-info", libmm_usim_set);
    amxm_module_add_function(mod, "retrieve-cell-usim-info", libmm_usim_retrieve);
    amxm_module_add_function(mod, "retrieve-cell-bearer-info", libmm_bearer_retrieve);

    SAH_TRACEZ_NOTICE(ME, "Module loaded");

    return 0;
}

static AMXM_DESTRUCTOR libmm_module_stop(void) {

    SAH_TRACEZ_NOTICE(ME, "Module stopped");

    amxc_llist_delete(&libmm_cell_ifaces, libmm_iface_delete);
    return 0;
}
