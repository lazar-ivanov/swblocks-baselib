#!/usr/bin/env python3
#
# This file is part of the swblocks-baselib library.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

"""
The built-in browser profiles: the published data of lexiforest/curl-impersonate, stored, and derived into the library's
header.

notes/plans/issues/l7-e-builtin-profiles-design.md - sections 3.1, 3.2 and 3.8, and 9's Q7. The source is
lexiforest/curl-impersonate, the maintained fork of the original lwthiker/curl-impersonate (the L7 plan's D-L7-1), and
the data directory's README.md tells where each stored file came from and under which licence. Two commands write files:

- import --release TAG [--original-licence FILE --original-commit SHA] CLONE reads a clone of a release of the fork and
  writes the stored sources into utf_baselib_h2profiles3's data directory: the cited recordings and the fork's licence
  byte for byte; the target table's entries and the struct which defines their fields, cut from patches/curl.patch;
  the original project's licence, which the fork's no longer carries; and PROVENANCE, which says where each file came
  from, with its sha256. The original's licence is a file downloaded at a pinned commit of lwthiker/curl-impersonate,
  given with that commit - or, given none, the one an earlier import stored. The clone is untrusted: this reads its
  regular files, and nothing outside it, and runs nothing in it, git included.
- generate reads only those stored sources and writes httpclient/impersonation/BuiltinProfileDocuments.h: every value
  the sources supply derived from them by the note's 3.2 table, and every value they do not taken from this script and
  named among the profile's deviations. It also writes the browsers' own values beside utf_baselib_h2profiles5's
  vectors, that module's data/browser-<family>.txt: each recording's hello as code points, its opening, and the
  fingerprints it states (notes/plans/issues/l7-h-vectors-and-refresh-design.md, 3.3).

check says whether the header and the browser files are what generate would write, and
scripts/tests/test_impersonation_builtin_profiles_unit.py asserts it, so that none of them is ever edited by hand.

A source this script cannot account for - a code point or an extension it does not know, or a frame or a key it
does not read - stops it with an error, because a refresh must decide what the new thing means; the hello's
comp_methods, record_version and session_id_length, and an extension's fields beyond those it reads, are taken as
present only. The whole refresh, every file it touches included, is
scripts/impersonation/refreshing-the-builtin-profiles.md.
"""

import argparse
import copy
import hashlib
import json
import re
import sys
from pathlib import Path

import yaml

REPOSITORY = Path(__file__).resolve().parents[2]
DATA = REPOSITORY / "src" / "utests" / "utf_baselib_h2profiles3" / "data"
HEADER = REPOSITORY / "src" / "include" / "baselib" / "httpclient" / "impersonation" / "BuiltinProfileDocuments.h"
BROWSER_FILES = REPOSITORY / "src" / "utests" / "utf_baselib_h2profiles5" / "data"

UPSTREAM = "https://github.com/lexiforest/curl-impersonate"
ORIGINAL = "https://github.com/lwthiker/curl-impersonate"
RECORDINGS = "tests/signatures"
PATCH = "patches/curl.patch"
LICENCE = "LICENSE"
ORIGINAL_LICENCE = "LICENSE.original"
EXCERPT = "curl.patch.excerpt"
PROVENANCE = "PROVENANCE"
STRUCT = "impersonate_opts"


class ProfileError(Exception):
    """A source this script cannot account for, or a stored file which is not the one PROVENANCE records."""


# ---------------------------------------------------------------------------------------------------------------------
# What this script holds: the families, and every value no source supplies
# ---------------------------------------------------------------------------------------------------------------------

# The families, in the header's order (the note's section 1). recording and target name each one's sources; version is
# how much of the browser's version its id carries; ladder is its accept-language rule (L7-F 3.8): Chromium's nine
# steps, or the recording's own - which for Safari no decision settled, so it is listed; sensitive says which fields the
# browser keeps out of the HPACK tables (HpackSensitiveFields, Http2Profile.h), and pseudo how it writes a request's
# pseudo-headers (HpackPseudoHeaders, there); hpack is the source of both, where it is known; liveness says how it
# checks a connection which has gone silent (LivenessCheck, there): Chromium's PINGs count up and Firefox's are zeros,
# by their sources, and what Safari does is not known; engine names what is known of its headers (ENGINES, below)
FAMILIES = (
    {"family": "chrome", "browser": "Chrome", "recording": "chrome_150.0.7871.127_macOS.yaml", "target": "chrome150",
     "version": "major", "ladder": "chromium", "sensitive": "IndexAsAnyOther", "pseudo": "OnlyAuthority",
     "hpack": "QUICHE's hpack_encoder.cc:72 at Chromium 150.0.7871.127", "liveness": "CountingPing",
     "engine": "chromium"},
    {"family": "edge", "browser": "Edge", "base": "chrome"},
    {"family": "firefox", "browser": "Firefox", "recording": "firefox_144.0.0_linux.yaml", "target": "firefox144",
     "version": "major", "ladder": "recorded", "sensitive": "NeverIndexShortCookies", "pseudo": "PathIsLiteral",
     "hpack": "Firefox 144.0's Http2Compression.cpp:1055-1168", "liveness": "ZeroPing", "engine": "gecko"},
    {"family": "safari", "browser": "Safari", "recording": "safari_26.0.1_macOS.yaml", "target": "safari2601",
     "version": "full", "ladder": "recorded, listed", "sensitive": "IndexAsAnyOther", "pseudo": "IndexAsAnyOther",
     "hpack": None, "liveness": "NoPing", "engine": None},
)

# Edge is Chrome below its brand headers (the note's 3.3): its sec-ch-ua names the second brand where Chrome's names the
# first, and its user-agent ends in the tail. The pair of recordings shows that shape and is checked for it here; kept
# names each header the pair differs in besides, whose value Edge takes from Chrome all the same - listed
EDGE = {
    "evidence": ("edge_120.0.2210.61_linux.yaml", "chrome_120.0.6099.71_linux.yaml"),
    "brand": ("Google Chrome", "Microsoft Edge"),
    "tail": " Edg/%s.0.0.0",
    "kept": ("accept",),
    # whether a hello carries padding follows its length (RFC 7685), not its browser (INFERRED), and of the pair only
    # Edge's carries it
    "unweighed": ("padding",),
    # only Chrome 120's recording has an empty SETTINGS before its HEADERS: where a client's ACK of the server's SETTINGS
    # falls is the capture's timing, not the browser's (INFERRED; the note's 3.7 reads Safari's so), and Edge takes
    # Chrome 150's opening whatever the pair shows
    "unweighed_frames": ("emptySettingsFirst",),
}

GRADE = "Approximate"  # Decision 2 (A) of 2026-09-30: no family's ClientHello can match on this build

# IANA's TLS registries, for the code points the recordings use
CIPHER_SUITES = {
    0x1301: "TLS_AES_128_GCM_SHA256",
    0x1302: "TLS_AES_256_GCM_SHA384",
    0x1303: "TLS_CHACHA20_POLY1305_SHA256",
    0xc02b: "TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256",
    0xc02f: "TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256",
    0xc02c: "TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384",
    0xc030: "TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384",
    0xcca9: "TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256",
    0xcca8: "TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256",
    0xc009: "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA",
    0xc00a: "TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA",
    0xc013: "TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA",
    0xc014: "TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA",
    0x009c: "TLS_RSA_WITH_AES_128_GCM_SHA256",
    0x009d: "TLS_RSA_WITH_AES_256_GCM_SHA384",
    0x002f: "TLS_RSA_WITH_AES_128_CBC_SHA",
    0x0035: "TLS_RSA_WITH_AES_256_CBC_SHA",
    0xc008: "TLS_ECDHE_ECDSA_WITH_3DES_EDE_CBC_SHA",
    0xc012: "TLS_ECDHE_RSA_WITH_3DES_EDE_CBC_SHA",
    0x000a: "TLS_RSA_WITH_3DES_EDE_CBC_SHA",
}

# The suites the linked OpenSSL compiles out, so that a profile cannot name them (the spike record, section 3)
COMPILED_OUT = (0xc008, 0xc012, 0x000a)

GROUPS = {
    0x11ec: "X25519MLKEM768",
    0x001d: "x25519",
    0x0017: "secp256r1",
    0x0018: "secp384r1",
    0x0019: "secp521r1",
    0x0100: "ffdhe2048",
    0x0101: "ffdhe3072",
}

SIGNATURE_ALGORITHMS = {
    0x0904: "mldsa44",
    0x0905: "mldsa65",
    0x0906: "mldsa87",
    0x0403: "ecdsa_secp256r1_sha256",
    0x0503: "ecdsa_secp384r1_sha384",
    0x0603: "ecdsa_secp521r1_sha512",
    0x0804: "rsa_pss_rsae_sha256",
    0x0805: "rsa_pss_rsae_sha384",
    0x0806: "rsa_pss_rsae_sha512",
    0x0401: "rsa_pkcs1_sha256",
    0x0501: "rsa_pkcs1_sha384",
    0x0601: "rsa_pkcs1_sha512",
    0x0203: "ecdsa_sha1",
    0x0201: "rsa_pkcs1_sha1",
}

# Named in a profile, and kept out of the hello by security level 2 (design D4)
SHA1 = ("ecdsa_sha1", "rsa_pkcs1_sha1")

# Each extension a recording names, in curl-impersonate's spelling: None where this library's hello can carry it, else
# what a deviation says of it (the spike record, section 1's "no" rows), in the order the deviations name them.
# pre_shared_key is not here: a hello which resumes a session is no source (the plan's F5)
EXTENSIONS = {
    "server_name": None,
    "status_request": None,
    "supported_groups": None,
    "ec_point_formats": None,
    "signature_algorithms": None,
    "application_layer_protocol_negotiation": None,
    "signed_certificate_timestamp": None,
    "padding": None,
    "encrypt_then_mac": None,
    "extended_master_secret": None,
    "session_ticket": None,
    "supported_versions": None,
    "psk_key_exchange_modes": None,
    "keyshare": None,
    "renegotiation_info": None,
    "compress_certificate": "compress_certificate (27) is not sent: the linked OpenSSL is built without a certificate "
                            "compressor",
    "record_size_limit": "record_size_limit (28) is not sent: it is not in OpenSSL's extension table",
    "delegated_credentials": "delegated_credentials (34) is not sent: never emulated (design D23)",
    "application_settings": "application_settings (ALPS, 17513) is not sent: OpenSSL has no ALPS",
    "application_settings_new": "application_settings (ALPS, 17613) is not sent: OpenSSL has no ALPS",
    "encrypted_client_hello": "encrypted_client_hello (65037) is not sent: the library offers no ECH",
}

# Each of those extensions' code point - IANA's, but for ALPS's two, which are Chromium's - by the same names: the
# browser files carry a hello's extensions as code points (the L7-H note, 3.3), so a new extension goes into both
# tables, which the pytest file holds to the same names
EXTENSION_CODES = {
    "server_name": 0,
    "status_request": 5,
    "supported_groups": 10,
    "ec_point_formats": 11,
    "signature_algorithms": 13,
    "application_layer_protocol_negotiation": 16,
    "signed_certificate_timestamp": 18,
    "padding": 21,
    "encrypt_then_mac": 22,
    "extended_master_secret": 23,
    "session_ticket": 35,
    "supported_versions": 43,
    "psk_key_exchange_modes": 45,
    "keyshare": 51,
    "renegotiation_info": 65281,
    "compress_certificate": 27,
    "record_size_limit": 28,
    "delegated_credentials": 34,
    "application_settings": 17513,
    "application_settings_new": 17613,
    "encrypted_client_hello": 65037,
}

# The recordings' TLS version names, and the value the browser files write for a GREASE one, which the recordings
# write as GREASE: any value of RFC 8701's form is dropped alike by JA3 and JA4
VERSION_CODES = {"TLS_VERSION_1_0": 0x0301, "TLS_VERSION_1_1": 0x0302, "TLS_VERSION_1_2": 0x0303,
                 "TLS_VERSION_1_3": 0x0304}
GREASE_CODE = 0x0a0a

# The profile's TLS switches, each the presence of an extension in the recording
SWITCHES = (
    ("sessionTicket", "session_ticket"),
    ("statusRequest", "status_request"),
    ("signedCertificateTimestamp", "signed_certificate_timestamp"),
    ("padding", "padding"),
    ("encryptThenMac", "encrypt_then_mac"),
)

POINT_FORMATS = [0, 1, 2]  # what OpenSSL offers; it has no setter (the spike record, section 1)
VERSIONS = ["TLS_VERSION_1_3", "TLS_VERSION_1_2"]  # what this library's hello offers
PSK_DHE_KE = 1

# The loader's SETTINGS ceilings (BrowserProfiles.h): a source above one is a decision, not a derivation
SETTINGS_CEILINGS = {0x1: 65536, 0x6: 262144}

HPACK_DEFAULTS = "http2: hpackIndexingPolicy Incremental and hpackEncoderTableSize 0 are the library's defaults; "
HPACK_UNSOURCED = HPACK_DEFAULTS + "HPACK representation is not sourced"
HPACK_SOURCED = (HPACK_DEFAULTS + "of the HPACK representation hpackSensitiveFields and hpackPseudoHeaders are "
                 "sourced, from %s")

HTTP2_DEVIATIONS = (
    "http2: windowUpdateThreshold 0 is the library's default, the window's own; when a browser updates a stream's "
    "window is not sourced",
)

# The four names the session computes (HeaderProfile.h), and the three whose values the loader composes
COMPUTED = ("host", "accept-encoding", "accept-language", "sec-fetch-site")
VERSION_HEADERS = ("user-agent", "sec-ch-ua", "sec-ch-ua-platform")

# The fetch and subresource kinds of a family without an engine below (the note's 3.4 and 9's Q3): the navigation's
# names and order, less the two the Fetch Metadata rules give a navigation only, with these values - the subresource an
# image - and sec-fetch-site's literal a page's request of its own origin
NAVIGATION_ONLY = ("upgrade-insecure-requests", "sec-fetch-user")
FETCH = {"accept": "*/*", "sec-fetch-mode": "cors", "sec-fetch-dest": "empty"}
SUBRESOURCE = {"accept": "image/png,image/svg+xml,image/*;q=0.8,*/*;q=0.5", "sec-fetch-mode": "no-cors",
               "sec-fetch-dest": "image"}
SAME_ORIGIN = "same-origin"
PLACEMENT = "Appended"

# What the browsers' own sources say of the headers, for the families whose engine is named above. The recordings are
# page loads without a body, a cookie or a referrer, so they show neither the other kinds nor where such a field goes.
# The files and lines are in Appendix B of notes/plans/http2-full-review-implementation-plan.md, and
# scripts/impersonation/refreshing-the-builtin-profiles.md says which of them to read again at a refresh
#
# order names every field of the kind in the browser's order. One with a colon is a mark, for a field which only some
# requests have (ProfileHeaderPlace, HeaderProfile.h). A navigation's order without its marks has to be the recording's.
# values are the kind's own, where the navigation has another value or none. weight is the octet of the weight in the
# priority of the HEADERS frame, where it is not the navigation's. firstStream is the one which the browser opens first,
# where that is not 1
CHROMIUM_START = ("host", "connection", "content-length:body", "content-length:empty-body")

# The order which comes out of Chromium's hash table when the page has no field of its own, and behind it what follows
# the table. headerMap is the order in which the browser's own go in: the client hints, then the user agent
CHROMIUM_TABLE = ("sec-ch-ua-platform", "user-agent", "sec-ch-ua", "sec-ch-ua-mobile")
CHROMIUM_LOAD = CHROMIUM_START + CHROMIUM_TABLE + (
    "accept", "origin:field", "sec-fetch-site", "sec-fetch-mode", "sec-fetch-dest", "referer:field", "accept-encoding",
    "accept-language", "cookie:field", "priority")
CHROMIUM_MAP = {"callerHeaderPlacement": "ChromiumMap",
                "headerMap": ["sec-ch-ua", "sec-ch-ua-mobile", "sec-ch-ua-platform", "user-agent"]}

# Firefox has one order for every kind, and the page's own fields go in front of the length
GECKO_START = ("host", "user-agent", "accept", "accept-language", "accept-encoding", "referer:field",
               "content-length:body", "origin:field", "connection", "cookie:field")
GECKO_LOAD = GECKO_START + ("sec-fetch-dest", "sec-fetch-mode", "sec-fetch-site", "priority",
                            "content-length:empty-body", "te")
GECKO_CALLER = {"callerHeaderPlacement": "BeforeAnchor", "callerHeaderAnchor": "content-length"}

OWN_PRIORITY = ("headers: a request's own priority goes to the place of the default one, where the browser leaves it "
                "among the request's other fields")

ENGINES = {
    "chromium": {
        "source": "Chromium 150.0.7871.127",
        "kinds": {
            "navigation": {
                "order": CHROMIUM_START + (
                    "sec-ch-ua", "sec-ch-ua-mobile", "sec-ch-ua-platform", "upgrade-insecure-requests", "user-agent",
                    "accept", "sec-fetch-site", "sec-fetch-mode", "sec-fetch-user", "sec-fetch-dest", "referer:field",
                    "accept-encoding", "accept-language", "cookie:field", "priority"),
                "caller": {"callerHeaderPlacement": "Appended"},
            },
            "fetch": {
                "order": CHROMIUM_LOAD, "caller": CHROMIUM_MAP, "weight": 219,
                "values": {"accept": "*/*", "sec-fetch-mode": "cors", "sec-fetch-dest": "empty", "priority": "u=1, i"},
            },
            "subresource": {
                "order": CHROMIUM_LOAD, "caller": CHROMIUM_MAP, "weight": 146,
                "values": {"accept": "image/avif,image/webp,image/apng,image/svg+xml,image/*,*/*;q=0.8",
                           "sec-fetch-mode": "no-cors", "sec-fetch-dest": "image", "priority": "i"},
            },
        },
        "http2": ("http2: every request depends on stream 0, where the browser names an earlier open request as the "
                  "parent of a new one",),
        "headers": ("headers: a navigation's own origin and content-type, which a form sends, go last, with the "
                    "caller's other fields",
                    "headers: priority goes out over HTTP/1.1 as well, where the browser sends none",
                    "headers: a cross-site request with credentials, such as an image's, has no "
                    "sec-fetch-storage-access, which the browser sends behind sec-fetch-dest", OWN_PRIORITY),
    },
    "gecko": {
        "source": "Firefox 144.0",
        "firstStream": 3,
        "isEmptyBodySentAsData": True,
        "kinds": {
            "navigation": {
                "order": GECKO_START + (
                    "upgrade-insecure-requests", "sec-fetch-dest", "sec-fetch-mode", "sec-fetch-site", "sec-fetch-user",
                    "priority", "content-length:empty-body", "te"),
                "caller": GECKO_CALLER,
            },
            "fetch": {
                "order": GECKO_LOAD, "caller": GECKO_CALLER, "weight": 21,
                "values": {"accept": "*/*", "sec-fetch-mode": "cors", "sec-fetch-dest": "empty", "priority": "u=4"},
            },
            "subresource": {
                "order": GECKO_LOAD, "caller": GECKO_CALLER, "weight": 11,
                "values": {"accept": "image/avif,image/webp,image/png,image/svg+xml,image/*;q=0.8,*/*;q=0.5",
                           "sec-fetch-mode": "no-cors", "sec-fetch-dest": "image", "priority": "u=5, i"},
            },
        },
        "http2": ("http2: a literal names its field by the first HPACK entry of that name (:path by 4), where the "
                  "browser takes the last one (5)",
                  "http2: a field of more than half the HPACK table goes into it, where the browser sends a literal "
                  "without indexing"),
        "headers": ("headers: a field which a request repeats goes out as often, where the browser joins the values "
                    "with a comma", OWN_PRIORITY),
    },
}

CHROMIUM_LADDER = ["0.9", "0.8", "0.7", "0.6", "0.5", "0.4", "0.3", "0.2", "0.1"]

# Over HTTP/1.1, the two names the list carries first (the note's 3.5), and the session's Cookie field, which no table
# spells
FIRST = ({"name": "host", "isComputed": True}, {"name": "connection", "value": "keep-alive"})
DERIVED_SPELLINGS = (("host", "Host"), ("connection", "Connection"), ("content-length", "Content-Length"),
                     ("origin", "Origin"), ("referer", "Referer"))
COOKIE_SPELLING = ("cookie", "Cookie")


def engine_header_deviations(engine):
    """What the header layer of a family with an engine derives, in a fixed order."""
    return [
        "headers: the values and the order of fetch and subresource, and where a request's own fields go, are from the "
        "source of %s, not from a recording" % engine["source"],
        "headers: the subresource kind is an image; a browser can give one another priority by its place on the page",
        "headers: sec-fetch-site's literal for fetch and subresource is same-origin, derived",
    ] + list(engine["headers"])


def common_header_deviations(priority):
    """What the header layer of a family without an engine derives, in a fixed order; priority is the navigation's, or
    None."""
    deviations = [
        "headers: over HTTP/1.1 the host marker goes first and connection: keep-alive second, derived; the source "
        "records HTTP/2 only",
        "headers: fetch and subresource follow the navigation's names and order, derived from the Fetch Metadata rules",
        "headers: fetch's accept is the Fetch Standard's */*; the subresource kind is an image, with the Fetch "
        "Standard's image accept",
    ]
    if priority is not None:
        deviations.append("headers: fetch's and subresource's priority is the navigation's %s; a browser's value for "
                          "them is not sourced" % priority)
    deviations += [
        "headers: sec-fetch-site's literal for fetch and subresource is same-origin, derived",
        "headers: caller headers are appended in every kind; where a browser puts origin and referer is not sourced",
        "headers: the Cookie field goes last, the session's; its position is not sourced",
    ]
    if priority is not None:
        deviations.append("headers: priority goes out over HTTP/1.1 as well; whether a browser sends it there is not "
                          "sourced")
    return deviations


# ---------------------------------------------------------------------------------------------------------------------
# Small helpers
# ---------------------------------------------------------------------------------------------------------------------

def expect_keys(mapping, allowed, where, required=None):
    """A mapping holding only keys this script reads, and all the ones it needs."""
    if not isinstance(mapping, dict):
        raise ProfileError("%s: not a mapping" % where)
    unknown = sorted(str(key) for key in mapping if key not in allowed)
    if unknown:
        raise ProfileError("%s: %s, which this script does not read" % (where, ", ".join(unknown)))
    missing = [key for key in (allowed if required is None else required) if key not in mapping]
    if missing:
        raise ProfileError("%s: no %s" % (where, ", ".join(missing)))


def joined(items):
    """a, b and c"""
    items = list(items)
    return items[0] if len(items) == 1 else ", ".join(items[:-1]) + " and " + items[-1]


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def capitalised(name):
    return "-".join(word[:1].upper() + word[1:] for word in name.split("-"))


# ---------------------------------------------------------------------------------------------------------------------
# Reading a recording: yaml.safe_load builds plain values only, so a file runs nothing
# ---------------------------------------------------------------------------------------------------------------------

GREASE = "GREASE"
HELLO_KEYS = ("ciphersuites", "comp_methods", "extensions", "handshake_version", "record_version", "session_id_length")
PSEUDO = ("method", "authority", "scheme", "path")


def read_recording(path):
    """A recording of curl-impersonate's tests/signatures, as what this script reads of it."""
    where = path.name
    with open(str(path), "rb") as stream:
        document = yaml.safe_load(stream)
    # third_party is other services' fingerprints of the same capture - Akamai's text, JA3 and JA3N, with their hashes
    # - each derived from the fields read here, so it is no source of a profile: it is read for the browser files only
    expect_keys(document, ("browser", "signature", "third_party"), where, required=("browser", "signature"))
    browser = document["browser"]
    expect_keys(browser, ("name", "os", "version"), where + ": browser")
    for key in ("name", "os", "version"):
        if not isinstance(browser[key], str):
            raise ProfileError("%s: browser %s is not a string" % (where, key))
    signature = document["signature"]
    expect_keys(signature, ("options", "http2", "tls_client_hello"), where + ": signature",
                required=("http2", "tls_client_hello"))
    options = signature.get("options") or {}
    expect_keys(options, ("tls_permute_extensions",), where + ": options", required=())
    # read_hello( ) first, which refuses what read_codes( ) relies on not meeting
    hello = read_hello(signature["tls_client_hello"], where + ": tls_client_hello")
    return {
        "file": path.name,
        "name": browser["name"],
        "os": browser["os"],
        "version": browser["version"],
        "permutes": options.get("tls_permute_extensions") is True,
        "hello": hello,
        "codes": read_codes(signature["tls_client_hello"], where + ": tls_client_hello"),
        "http2": read_http2(signature["http2"], where + ": http2"),
        "stated": read_stated(document.get("third_party"), where + ": third_party"),
    }


def read_hello(hello, where):
    expect_keys(hello, HELLO_KEYS, where, required=("ciphersuites", "extensions"))
    result = {"grease": False, "suites": [], "extensions": {}}
    for suite in hello["ciphersuites"]:
        if suite == GREASE:
            result["grease"] = True
        elif suite in CIPHER_SUITES and suite not in result["suites"]:
            result["suites"].append(suite)
        else:
            raise ProfileError("%s: cipher suite %r, which this script does not know or the hello repeats" %
                               (where, suite))
    for extension in hello["extensions"]:
        kind = extension.get("type") if isinstance(extension, dict) else None
        if kind == GREASE:
            result["grease"] = True
        elif kind == "pre_shared_key":
            raise ProfileError("%s: pre_shared_key - a hello which resumes a session is no source" % where)
        elif kind not in EXTENSIONS:
            raise ProfileError("%s: extension %r, which this script does not know" % (where, kind))
        elif kind in result["extensions"]:
            raise ProfileError("%s: extension %s twice" % (where, kind))
        else:
            result["extensions"][kind] = extension
    return result


def code_point(value, where, bits=16):
    """A code point as the browser files write it: GREASE as GREASE_CODE, and any other a number which fits."""
    if value == GREASE and bits == 16:
        return GREASE_CODE
    if isinstance(value, bool) or not isinstance(value, int) or not 0 <= value < 1 << bits:
        raise ProfileError("%s: %r is not a code point" % (where, value))
    return value


def read_codes(hello, where):
    """The hello as the browser files carry it (the L7-H note, 3.3): each list in the order sent, as code points,
    repeats and GREASE included, since the browser's fingerprints are of the hello as sent; and the ALPN protocols as
    strings. An extension the hello does not carry gives an empty list, as JA3 and JA4 read its absence."""

    def listed(kind, key):
        found = [extension for extension in hello["extensions"] if extension.get("type") == kind]
        if found and not isinstance(found[0].get(key), list):
            raise ProfileError("%s: %s carries no list %s" % (where, kind, key))
        return found[0][key] if found else []

    if hello.get("handshake_version") not in VERSION_CODES:
        raise ProfileError("%s: handshake_version %r" % (where, hello.get("handshake_version")))
    extensions = []
    for extension in hello["extensions"]:
        kind = extension["type"]
        if kind != GREASE and kind not in EXTENSION_CODES:
            raise ProfileError("%s: extension %s, which EXTENSION_CODES does not name" % (where, kind))
        extensions.append(GREASE_CODE if kind == GREASE else EXTENSION_CODES[kind])
    versions = []
    for name in listed("supported_versions", "supported_versions"):
        if name != GREASE and name not in VERSION_CODES:
            raise ProfileError("%s: supported version %r" % (where, name))
        versions.append(GREASE_CODE if name == GREASE else VERSION_CODES[name])
    shares = []
    for share in listed("keyshare", "key_shares"):
        if not isinstance(share, dict) or "group" not in share:
            raise ProfileError("%s: a key share %r" % (where, share))
        shares.append(code_point(share["group"], where + ": key share"))
    protocols = listed("application_layer_protocol_negotiation", "alpn_list")
    for protocol in protocols:
        if not isinstance(protocol, str) or not protocol or not all(32 < ord(char) < 127 for char in protocol):
            raise ProfileError("%s: the ALPN protocol %r" % (where, protocol))
    return {
        "legacy-version": VERSION_CODES[hello["handshake_version"]],
        "cipher-suites": [code_point(suite, where + ": cipher suite") for suite in hello["ciphersuites"]],
        "extensions": extensions,
        "supported-groups": [code_point(group, where + ": group")
                             for group in listed("supported_groups", "supported_groups")],
        "ec-point-formats": [code_point(point, where + ": point format", 8)
                             for point in listed("ec_point_formats", "ec_point_formats")],
        "signature-algorithms": [code_point(scheme, where + ": signature algorithm")
                                 for scheme in listed("signature_algorithms", "sig_hash_algs")],
        "supported-versions": versions,
        "alpn-protocols": list(protocols),
        "key-share-groups": shares,
    }


# What a recording's third_party may state, each by the section the browser files give it, in their order; its
# user_agent is the recording's own header, which the profile carries already
STATED = (("ja3_text", "stated.ja3"), ("ja3_hash", "stated.ja3-hash"), ("ja3n_text", "stated.ja3n"),
          ("ja3n_hash", "stated.ja3n-hash"), ("akamai_text", "stated.akamai"), ("akamai_hash", "stated.akamai-hash"))
STATED_HASHES = (("ja3_text", "ja3_hash"), ("ja3n_text", "ja3n_hash"), ("akamai_text", "akamai_hash"))


def read_stated(third_party, where):
    """The fingerprints a recording states of its capture, each held to itself: a hash must be its text's MD5, which
    is what each of the three is."""
    if third_party is None:
        return {}
    expect_keys(third_party, [key for key, _ in STATED] + ["user_agent"], where, required=())
    stated = {}
    for key, _ in STATED:
        if key in third_party:
            value = third_party[key]
            if not isinstance(value, str) or not value or not all(32 < ord(char) < 127 for char in value):
                raise ProfileError("%s: %s is not a printable string" % (where, key))
            stated[key] = value
    for text, digest in STATED_HASHES:
        if (text in stated) != (digest in stated):
            raise ProfileError("%s: %s without %s" % (where, text if text in stated else digest,
                                                      digest if text in stated else text))
        if text in stated and hashlib.md5(stated[text].encode("ascii")).hexdigest() != stated[digest]:
            raise ProfileError("%s: %s is not the MD5 of %s" % (where, digest, text))
    return stated


def read_http2(http2, where):
    expect_keys(http2, ("frames",), where)
    result = {"settings": None, "window": None, "headers": None, "emptySettingsFirst": False}
    for frame in http2["frames"]:
        kind = frame.get("frame_type") if isinstance(frame, dict) else None
        if kind == "SETTINGS":
            expect_keys(frame, ("frame_type", "settings", "stream_id"), where + ": SETTINGS")
            if frame["stream_id"] != 0:
                raise ProfileError("%s: SETTINGS on stream %r" % (where, frame["stream_id"]))
            if result["settings"] is None:
                result["settings"] = []
                for setting in frame["settings"]:
                    expect_keys(setting, ("key", "value"), where + ": SETTINGS")
                    result["settings"].append((setting["key"], setting["value"]))
            elif frame["settings"]:
                raise ProfileError("%s: a second SETTINGS which carries settings" % where)
            elif result["headers"] is None:
                result["emptySettingsFirst"] = True
        elif kind == "WINDOW_UPDATE":
            expect_keys(frame, ("frame_type", "stream_id", "window_size_increment"), where + ": WINDOW_UPDATE")
            if frame["stream_id"] != 0 or result["window"] is not None:
                raise ProfileError("%s: a WINDOW_UPDATE this script does not read" % where)
            result["window"] = frame["window_size_increment"]
        elif kind == "HEADERS":
            expect_keys(frame, ("frame_type", "headers", "pseudo_headers", "stream_id"), where + ": HEADERS")
            if result["headers"] is not None:
                raise ProfileError("%s: a second HEADERS" % where)
            pseudo = [str(name).lstrip(":") for name in frame["pseudo_headers"]]
            if sorted(pseudo) != sorted(PSEUDO):
                raise ProfileError("%s: pseudo-headers %r" % (where, frame["pseudo_headers"]))
            result["headers"] = {"fields": [split_field(field, where) for field in frame["headers"]],
                                 "pseudo": pseudo, "stream": frame["stream_id"]}
        else:
            raise ProfileError("%s: a %s frame, which this script does not read" % (where, kind))
    for key in ("settings", "window", "headers"):
        if result[key] is None:
            raise ProfileError("%s: no %s" % (where, key))
    return result


FIELD_NAME = re.compile(r"[a-z0-9!#$%&'*+.^_`|~-]+\Z")


def split_field(field, where):
    name, separator, value = str(field).partition(": ")
    if not separator or not FIELD_NAME.match(name):
        raise ProfileError("%s: the field %r" % (where, field))
    return name, value


# ---------------------------------------------------------------------------------------------------------------------
# Reading the target table's excerpt: each entry is a C designated initializer
# ---------------------------------------------------------------------------------------------------------------------

C_TOKEN = re.compile(r'\s+|//[^\n]*|/\*.*?\*/|("(?:[^"\\\n]|\\.)*")|([A-Za-z_][A-Za-z0-9_]*)|(-?[0-9]+)|([{}=,.|])',
                     re.S)
C_ESCAPES = {'\\"': '"', "\\\\": "\\"}
C_NAMES = {"true": True, "false": False, "NULL": None}


def c_tokens(text, where):
    tokens, position = [], 0
    while position < len(text):
        match = C_TOKEN.match(text, position)
        if match is None:
            raise ProfileError("%s: %r, which this script does not read" % (where, text[position:position + 20]))
        position = match.end()
        string, name, number, punctuation = match.groups()
        if string is not None:
            body = string[1:-1]
            for escape in re.findall(r"\\.", body):
                if escape not in C_ESCAPES:
                    raise ProfileError("%s: the escape %s, which this script does not read" % (where, escape))
            tokens.append(("string", re.sub(r"\\.", lambda found: C_ESCAPES[found.group(0)], body)))
        elif name is not None:
            tokens.append(("name", name))
        elif number is not None:
            tokens.append(("number", int(number)))
        elif punctuation is not None:
            tokens.append((punctuation, punctuation))
    return tokens


def read_entry(lines, where):
    """One entry of the table, from its lines in the patch: a mapping of its fields."""
    for line in lines:
        if not line.startswith("+"):
            raise ProfileError("%s: a line the patch does not add" % where)
    tokens = c_tokens("\n".join(line[1:] for line in lines), where)
    position = [0]

    def take(kind=None):
        if position[0] >= len(tokens):
            raise ProfileError("%s: the entry ends early" % where)
        token = tokens[position[0]]
        if kind is not None and token[0] != kind:
            raise ProfileError("%s: %r where %s belongs" % (where, token[1], kind))
        position[0] += 1
        return token

    def peek():
        return tokens[position[0]][0] if position[0] < len(tokens) else None

    def strings():
        text = take("string")[1]
        while peek() == "string":
            text += take("string")[1]
        return text

    def value():
        kind = peek()
        if kind == "string":
            return strings()
        if kind == "number":
            return take()[1]
        if kind == "name":
            names = [take()[1]]
            while peek() == "|":
                take("|")
                names.append(take("name")[1])
            return C_NAMES.get(names[0], names[0]) if len(names) == 1 else " | ".join(names)
        take("{")
        items = []
        while peek() != "}":
            items.append(strings())
            if peek() == ",":
                take(",")
        take("}")
        return items

    fields = {}
    take("{")
    while peek() != "}":
        take(".")
        name = take("name")[1]
        take("=")
        if name in fields:
            raise ProfileError("%s: .%s twice" % (where, name))
        fields[name] = value()
        if peek() == ",":
            take(",")
    take("}")
    if peek() == ",":
        take(",")
    if peek() is not None:
        raise ProfileError("%s: text after the entry" % where)
    return fields


# ---------------------------------------------------------------------------------------------------------------------
# PROVENANCE
# ---------------------------------------------------------------------------------------------------------------------

def read_provenance(data):
    """PROVENANCE, checked against the files it names: a stored file which is not the one recorded stops the script."""
    result = {"files": [], "original-files": [], "parts": {}}
    for line in (data / PROVENANCE).read_text(encoding="ascii").splitlines():
        if not line or line.startswith("#"):
            continue
        key, separator, rest = line.partition(": ")
        fields = rest.split()
        if not separator:
            raise ProfileError("%s: the line %r" % (PROVENANCE, line))
        if key in ("repository", "release", "commit", "original", "original-commit", "licence"):
            result[key] = rest
        elif key in ("file", "original-file") and len(fields) == 3:
            result["files"].append(tuple(fields))
            if key == "original-file":
                result["original-files"].append(tuple(fields))
        elif key == "patch" and len(fields) == 3:
            result["patch"] = (fields[0], fields[1], int(fields[2]))
        elif key == "part" and len(fields) == 3:
            result["parts"][fields[0]] = (span(fields[1]), span(fields[2]))
        else:
            raise ProfileError("%s: the line %r" % (PROVENANCE, line))
    for key in ("repository", "release", "commit", "original", "original-commit", "licence", "patch"):
        if key not in result:
            raise ProfileError("%s: no %s" % (PROVENANCE, key))
    for name, _, digest in result["files"]:
        if sha256((data / name).read_bytes()) != digest:
            raise ProfileError("%s is not the file %s records" % (name, PROVENANCE))
    return result


def repository_name(url):
    """owner/name, from a GitHub repository's URL: what each profile's citation names."""
    match = re.match(r"https://github\.com/([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+?)(?:\.git)?/?\Z", url)
    if match is None:
        raise ProfileError("%s: the repository %r" % (PROVENANCE, url))
    return match.group(1)


def span(text):
    first, separator, last = text.partition("-")
    if not separator or not first.isdigit() or not last.isdigit() or int(first) > int(last):
        raise ProfileError("%s: the line span %r" % (PROVENANCE, text))
    return int(first), int(last)


# ---------------------------------------------------------------------------------------------------------------------
# The derivation, by the note's 3.2 table
# ---------------------------------------------------------------------------------------------------------------------

def derive_tls(hello, browser, where):
    """The TLS layer and its deviations: each code point by its IANA name, GREASE dropped, a repeat named once, a name
    the linked OpenSSL cannot name left out, and everything the hello carries which this one cannot, listed."""
    extensions = hello["extensions"]
    grease = hello["grease"]

    def extension(kind):
        if kind not in extensions:
            raise ProfileError("%s: no %s" % (where, kind))
        return extensions[kind]

    suites13 = [CIPHER_SUITES[code] for code in hello["suites"] if code >> 8 == 0x13]
    suites12 = [CIPHER_SUITES[code] for code in hello["suites"] if code >> 8 != 0x13 and code not in COMPILED_OUT]
    left_out = [CIPHER_SUITES[code] for code in hello["suites"] if code in COMPILED_OUT]

    groups = []
    for code in extension("supported_groups")["supported_groups"]:
        if code == GREASE:
            grease = True
        elif code in GROUPS and GROUPS[code] not in groups:
            groups.append(GROUPS[code])
        else:
            raise ProfileError("%s: group %r, which this script does not know or the hello repeats" % (where, code))
    shares = []
    for share in extension("keyshare")["key_shares"]:
        code = share.get("group")
        if code == GREASE:
            grease = True
        elif code in GROUPS and GROUPS[code] in groups and GROUPS[code] not in shares:
            shares.append(GROUPS[code])
        else:
            raise ProfileError("%s: key share %r, which names no group of the hello's" % (where, code))
    if shares != [name for name in groups if name in shares]:
        raise ProfileError("%s: key shares out of the groups' order, which a profile cannot say" % where)

    algorithms, repeats = [], {}
    for code in extension("signature_algorithms")["sig_hash_algs"]:
        if code == GREASE:
            grease = True
        elif code not in SIGNATURE_ALGORITHMS:
            raise ProfileError("%s: signature algorithm %r, which this script does not know" % (where, code))
        elif SIGNATURE_ALGORITHMS[code] in algorithms:
            repeats[SIGNATURE_ALGORITHMS[code]] = repeats.get(SIGNATURE_ALGORITHMS[code], 1) + 1
        else:
            algorithms.append(SIGNATURE_ALGORITHMS[code])

    versions = extension("supported_versions")["supported_versions"]
    grease = grease or GREASE in versions
    if [version for version in versions if version != GREASE] != VERSIONS:
        raise ProfileError("%s: supported versions %r, where this library offers TLS 1.3 and 1.2" % (where, versions))
    if "psk_key_exchange_modes" in extensions and extensions["psk_key_exchange_modes"].get("psk_ke_mode") != PSK_DHE_KE:
        raise ProfileError("%s: a psk_key_exchange_modes other than psk_dhe_ke" % where)

    tls = {
        "cipherSuitesTls12": suites12,
        "cipherSuitesTls13": suites13,
        "groups": [{"name": name, "keyShare": name in shares} for name in groups],
        "signatureAlgorithms": algorithms,
        "alpnProtocols": list(extension("application_layer_protocol_negotiation")["alpn_list"]),
    }
    for switch, kind in SWITCHES:
        tls[switch] = kind in extensions

    deviations = ["tls: " + EXTENSIONS[kind] for kind in EXTENSIONS if EXTENSIONS[kind] and kind in extensions]
    if left_out:
        one = len(left_out) == 1
        deviations.append("tls: %s %s left out: the linked OpenSSL compiles %s out" %
                          (joined(left_out), "is" if one else "are", "it" if one else "them"))
    for name in algorithms:
        if name in repeats:
            deviations.append("tls: %s, which the recording lists %s, is named once" %
                              (name, "twice" if repeats[name] == 2 else "%d times" % repeats[name]))
    sha1 = [name for name in algorithms if name in SHA1]
    if sha1:
        deviations.append("tls: %s %s named but not sent: security level 2 keeps SHA-1 out" %
                          (joined(sha1), "is" if len(sha1) == 1 else "are"))
    if grease:
        deviations.append("tls: no GREASE value is sent")
    if hello.get("permutes"):
        deviations.append("tls: the extensions go out in OpenSSL's fixed order, where %s permutes them" % browser)
    else:
        deviations.append("tls: the extensions go out in OpenSSL's fixed order, not the recording's")
    formats = extensions.get("ec_point_formats", {}).get("ec_point_formats", [])
    if formats != POINT_FORMATS:
        deviations.append("tls: ec_point_formats offers 0, 1 and 2, where the recording offers %s" %
                          (joined([str(item) for item in formats]) if formats else "none"))
    return tls, deviations


def derive_http2(recorded, entry, where, family):
    """The HTTP/2 layer and its deviations: the recording's opening, and the HEADERS priority and the cookie
    crumbling from the target table, which the recording does not carry. The rest is the family's."""
    settings = []
    for key, value in recorded["settings"]:
        if key in SETTINGS_CEILINGS and value > SETTINGS_CEILINGS[key]:
            raise ProfileError("%s: SETTINGS %d is %d, above the loader's ceiling" % (where, key, value))
        settings.append({"id": key, "value": value})
    if entry.get("http2_streams") is not None:
        raise ProfileError("%s: the table's http2_streams, which this script does not read" % where)

    deviations = []
    if recorded["headers"]["stream"] != 1:
        first = ENGINES[family["engine"]].get("firstStream") if family["engine"] else None
        deviations.append("http2: the first request goes on stream 1; the recording's is on stream %d, %s" % (
            recorded["headers"]["stream"], "and the browser opens stream %d first" % first if first else
            "which the source cannot show was the connection's first"))
    if recorded["emptySettingsFirst"]:
        deviations.append("http2: the recording sends an empty SETTINGS before its first HEADERS; this client sends "
                          "the request with its preface")
    if entry.get("http2_no_priority") is True:
        priority = {"isSet": False}
    else:
        weight = entry.get("http2_stream_weight")
        exclusive = entry.get("http2_stream_exclusive", 0)
        if not isinstance(weight, int) or not 1 <= weight <= 256 or exclusive not in (0, 1):
            raise ProfileError("%s: the table's HEADERS priority, %r and %r" % (where, weight, exclusive))
        # The model holds the octet on the wire, the weight less one (BrowserProfiles.h)
        priority = {"isSet": True, "streamDependency": 0, "weight": weight - 1, "exclusive": exclusive == 1}
        deviations.append("http2: headersPriority's streamDependency 0 is derived; the target table names none")
    deviations.append(HPACK_SOURCED % family["hpack"] if family["hpack"] else HPACK_UNSOURCED)
    deviations += HTTP2_DEVIATIONS
    if family["engine"]:
        deviations += ENGINES[family["engine"]]["http2"]
    if family["liveness"] == "NoPing":
        deviations.append("http2: a connection which has gone silent is given up without a PING; whether the browser "
                          "sends one is not sourced")

    http2 = {
        "settings": settings,
        "connectionWindowUpdateIncrement": recorded["window"],
        "windowUpdateThreshold": 0,
        "idleStreamPriorities": [],
        "headersPriority": priority,
        "pseudoHeaderOrder": recorded["headers"]["pseudo"],
        "hpackEncoderTableSize": 0,
        "hpackIndexingPolicy": "Incremental",
        "hpackSensitiveFields": family["sensitive"],
        "hpackPseudoHeaders": family["pseudo"],
        "cookieCrumbling": entry.get("split_cookies") is True,
        "livenessCheck": family["liveness"],
    }
    return http2, deviations


SF_BRAND = re.compile(r'"((?:[^"\\]|\\.)*)"(?:;v="((?:[^"\\]|\\.)*)")?')


def parse_brands(text, where):
    """sec-ch-ua's structured-field list (RFC 8941), in the one shape a browser sends it."""
    brands, position = [], 0
    while True:
        match = SF_BRAND.match(text, position)
        if match is None:
            raise ProfileError("%s: sec-ch-ua %r" % (where, text))
        brand = {"brand": re.sub(r"\\(.)", r"\1", match.group(1))}
        if match.group(2) is not None:
            brand["version"] = re.sub(r"\\(.)", r"\1", match.group(2))
        brands.append(brand)
        position = match.end()
        if position == len(text):
            break
        if not text.startswith(", ", position):
            raise ProfileError("%s: sec-ch-ua %r" % (where, text))
        position += 2
    if compose_brands(brands) != text:
        raise ProfileError("%s: sec-ch-ua %r, which the loader would not compose back" % (where, text))
    return brands


def compose_brands(brands):
    """As the loader composes sec-ch-ua (BrowserProfiles.h, the version strings)."""
    def quoted(text):
        return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'
    return ", ".join(quoted(brand["brand"]) + (";v=" + quoted(brand["version"]) if "version" in brand else "")
                     for brand in brands)


def parse_platform(text, where):
    if len(text) < 2 or text[0] != '"' or text[-1] != '"' or '"' in text[1:-1] or "\\" in text:
        raise ProfileError("%s: sec-ch-ua-platform %r" % (where, text))
    return text[1:-1]


def ladder_of(value, where):
    """The q-values a recorded accept-language gives each language after its first."""
    steps = []
    for index, language in enumerate(value.split(",")):
        name, separator, quality = language.partition(";q=")
        if index == 0 and separator:
            raise ProfileError("%s: accept-language %r" % (where, value))
        if index > 0:
            if not separator or not re.match(r"0\.[0-9]{1,3}\Z", quality):
                raise ProfileError("%s: accept-language %r" % (where, value))
            steps.append(quality)
    if not steps:
        raise ProfileError("%s: accept-language %r names one language only" % (where, value))
    return steps


def engine_kind(engine, name, navigation, where):
    """One kind of a family with an engine: its list in the browser's order, with the marks, and where the caller's
    fields go. navigation is the recording's, with the two HTTP/1.1 names."""
    spec = engine["kinds"][name]
    recorded = dict((item["name"], item) for item in navigation)
    headers = []
    for entry in spec["order"]:
        field, _, place = entry.partition(":")
        if place:
            headers.append({"name": field, "place": place})
            continue
        if field not in recorded:
            raise ProfileError("%s: no recorded %s, which %s sends" % (where, field, engine["source"]))
        item = dict(recorded[field])
        if name != "navigation" and field == "sec-fetch-site":
            item["value"] = SAME_ORIGIN
        if field in spec.get("values", {}):
            item["value"] = spec["values"][field]
        headers.append(item)
    if name == "navigation":
        # the two HTTP/1.1 names are not the recording's, which is of HTTP/2
        ours = [item["name"] for item in headers if "place" not in item and item["name"] not in ("host", "connection")]
        theirs = [item["name"] for item in navigation if item["name"] not in ("host", "connection")]
        if ours != theirs:
            raise ProfileError("%s: the recorded navigation is not in the order of %s" % (where, engine["source"]))
    result = {"defaultHeaders": headers}
    result.update(copy.deepcopy(spec["caller"]))
    if "weight" in spec:
        result["http2HeadersWeight"] = spec["weight"]
    if engine.get("isEmptyBodySentAsData"):
        result["isEmptyBodySentAsData"] = True
    return result


def derive_headers(recorded, entry, family, where):
    """The header layer, its version strings and their deviations: the recording's navigation, with the two HTTP/1.1
    names and the computed names marked; the other kinds, from the browser's source where the family has an engine and
    otherwise derived from the navigation; the HTTP/1.1 spellings from the table."""
    navigation = [dict(item) for item in FIRST]
    versions, values = {}, {}
    for name, value in recorded["headers"]["fields"]:
        if name in values or name in ("host", "connection", "cookie"):
            raise ProfileError("%s: a recorded %s" % (where, name))
        values[name] = value
        if name in VERSION_HEADERS:
            navigation.append({"name": name})
            versions[name] = value
        elif name == "accept-encoding":
            navigation.append({"name": name, "isComputed": True})
        elif name in COMPUTED:
            navigation.append({"name": name, "value": value, "isComputed": True})
        else:
            navigation.append({"name": name, "value": value})
    for name in ("user-agent", "accept", "accept-encoding", "accept-language", "sec-fetch-site", "sec-fetch-mode",
                 "sec-fetch-dest"):
        if name not in values:
            raise ProfileError("%s: no recorded %s" % (where, name))

    def derived(kind):
        headers = []
        for item in navigation:
            if item["name"] in NAVIGATION_ONLY:
                continue
            item = dict(item)
            if item["name"] in kind:
                item["value"] = kind[item["name"]]
            elif item["name"] == "sec-fetch-site":
                item["value"] = SAME_ORIGIN
            headers.append(item)
        return headers

    table = [table_field(field, where) for field in entry.get("http_headers") or []]
    if [name.lower() for name, _ in table] != [name for name, _ in recorded["headers"]["fields"]]:
        raise ProfileError("%s: the table's headers are not the recording's" % where)
    spelled = dict((name.lower(), name) for name, _ in table if name != name.lower())
    if family["engine"]:
        engine = ENGINES[family["engine"]]
        deviations = engine_header_deviations(engine)
        kinds = dict((name, engine_kind(engine, name, navigation, where)) for name in engine["kinds"])
    else:
        deviations = common_header_deviations(values.get("priority"))
        kinds = dict((name, {"defaultHeaders": headers, "callerHeaderPlacement": PLACEMENT}) for name, headers in (
            ("navigation", navigation), ("fetch", derived(FETCH)), ("subresource", derived(SUBRESOURCE))))
        if "te" in values:
            deviations.append("headers: te: %s is kept off HTTP/1.1 by the driver's TE rule (CS-14); that %s sends it "
                              "over HTTP/2 only is inferred" % (values["te"], family["browser"]))
    names = []
    for kind in kinds.values():
        names += [item["name"] for item in kind["defaultHeaders"] if item["name"] not in names]
    if COOKIE_SPELLING[0] not in names:
        names.append(COOKIE_SPELLING[0])
    if spelled:
        spellings = dict(DERIVED_SPELLINGS + (COOKIE_SPELLING,))
        spellings.update(spelled)
        case_map = dict((name, spellings[name]) for name in names if name in spellings)
        deviations.append("headers: the HTTP/1.1 spelling of %s is derived; the target table spells the rest" % joined(
            sorted((name for name in case_map if name not in spelled), key=[
                name for name, _ in DERIVED_SPELLINGS + (COOKIE_SPELLING,)].index)))
    else:
        case_map = dict((name, capitalised(name)) for name in names)
        deviations.append("headers: the whole HTTP/1.1 case map is derived: the target table spells %s's names in "
                          "lower case" % family["browser"])

    if family["ladder"] == "chromium":
        recorded = ladder_of(values["accept-language"], where)
        if CHROMIUM_LADDER[:len(recorded)] != recorded:
            raise ProfileError("%s: accept-language %r does not begin Chromium's ladder" %
                               (where, values["accept-language"]))
        ladder = list(CHROMIUM_LADDER)
    else:
        ladder = ladder_of(values["accept-language"], where)
        if family["ladder"] == "recorded, listed":
            deviations.append("headers: the accept-language ladder is the recording's %s, derived" %
                              ("one step, " + ladder[0] if len(ladder) == 1 else "steps, " + joined(ladder)))

    for kind in kinds.values():
        kind["http1CaseMap"] = case_map
    headers = {
        "navigation": kinds["navigation"],
        "fetch": kinds["fetch"],
        "subresource": kinds["subresource"],
        "acceptEncoding": values["accept-encoding"].split(", "),
        "acceptLanguageQValues": ladder,
    }
    strings = {"userAgent": versions["user-agent"]}
    if "sec-ch-ua" in versions:
        strings["secChUaBrands"] = parse_brands(versions["sec-ch-ua"], where)
        if "sec-ch-ua-platform" not in versions:
            raise ProfileError("%s: sec-ch-ua without sec-ch-ua-platform" % where)
        strings["platform"] = parse_platform(versions["sec-ch-ua-platform"], where)
    elif "sec-ch-ua-platform" in versions:
        raise ProfileError("%s: sec-ch-ua-platform without sec-ch-ua" % where)
    return headers, strings, deviations


TABLE_FIELD = re.compile(r"([A-Za-z0-9-]+): (.*)\Z")


def table_field(field, where):
    match = TABLE_FIELD.match(field)
    if match is None:
        raise ProfileError("%s: the table's header %r" % (where, field))
    return match.group(1), match.group(2)


def identity(recording, family, where):
    if recording["name"] != family["family"]:
        raise ProfileError("%s: a recording of %s" % (where, recording["name"]))
    version = recording["version"].split(".")[0] if family["version"] == "major" else recording["version"]
    return "%s-%s-%s" % (family["family"], version, recording["os"].lower()), version


def derive_profile(family, recording, entry, citation):
    """One family's document, in the data model's order of properties."""
    where = recording["file"]
    identifier, version = identity(recording, family, where)
    hello = dict(recording["hello"], permutes=recording["permutes"])
    tls, tls_deviations = derive_tls(hello, family["browser"], where)
    http2, http2_deviations = derive_http2(recording["http2"], entry, where, family)
    headers, strings, headers_deviations = derive_headers(recording["http2"], entry, family, where)
    document = {
        "id": identifier,
        "family": family["family"],
        "grade": GRADE,
        "deviations": [citation] + tls_deviations + http2_deviations + headers_deviations,
        "tls": tls,
        "http2": http2,
        "headers": headers,
    }
    document.update(strings)
    brief = "%s %s on %s" % (family["browser"], version, recording["os"])
    return document, brief, version


def edge_differences(edge, chrome, where):
    """The pair's differences beyond the brand and the user-agent's tail, each one EDGE keeps from Chrome: anything
    else they differ in stops the script, since it would break the rule the pair stands as evidence for."""
    old, new = EDGE["brand"]
    major = edge["version"].split(".")[0]
    if edge["name"] != "edge" or chrome["name"] != "chrome" or chrome["version"].split(".")[0] != major:
        raise ProfileError("%s: not an Edge and a Chrome of one release" % where)
    for key in ("settings", "window", "emptySettingsFirst"):
        if edge["http2"][key] != chrome["http2"][key] and key not in EDGE["unweighed_frames"]:
            raise ProfileError("%s: the pair's HTTP/2 openings differ in %s" % (where, key))
    for key in ("pseudo", "stream"):
        if edge["http2"]["headers"][key] != chrome["http2"]["headers"][key]:
            raise ProfileError("%s: the pair's HEADERS differ in %s" % (where, key))
    if edge["permutes"] != chrome["permutes"]:
        raise ProfileError("%s: the pair differ in whether they permute their extensions" % where)
    for key in ("suites", "grease"):
        if edge["hello"][key] != chrome["hello"][key]:
            raise ProfileError("%s: the pair's hellos differ in %s" % (where, key))
    weighed = [sorted(kind for kind in hello["extensions"] if kind not in EDGE["unweighed"])
               for hello in (edge["hello"], chrome["hello"])]
    if weighed[0] != weighed[1]:
        raise ProfileError("%s: the pair's hellos carry different extensions" % where)
    for kind in weighed[0]:
        if edge["hello"]["extensions"][kind] != chrome["hello"]["extensions"][kind]:
            raise ProfileError("%s: the pair's hellos differ in %s" % (where, kind))
    fields, others = edge["http2"]["headers"]["fields"], chrome["http2"]["headers"]["fields"]
    if [name for name, _ in fields] != [name for name, _ in others]:
        raise ProfileError("%s: the pair's headers differ in their names or order" % where)
    kept = []
    for (name, value), (_, other) in zip(fields, others):
        if name == "sec-ch-ua":
            if other.count('"%s"' % old) != 1 or value != other.replace('"%s"' % old, '"%s"' % new):
                raise ProfileError("%s: the pair's sec-ch-ua differ in more than the brand" % where)
        elif name == "user-agent":
            if value != other + EDGE["tail"] % major:
                raise ProfileError("%s: the pair's user-agents differ in more than the tail" % where)
        elif value != other:
            if name not in EDGE["kept"]:
                raise ProfileError("%s: the pair's %s differ" % (where, name))
            items, base = value.split(","), other.split(",")
            missing = [item for item in base if item not in items]
            how = ("without " + joined(missing)) if missing and all(item in base for item in items) else \
                "with another value"
            kept.append((name, "Edge %s's recording differs from Chrome %s's in it, %s" % (major, major, how)))
    return kept


def derive_edge(base, edge, chrome, cite):
    """Edge's document: Chrome's, with its own id, family, brand and user-agent's tail (the note's 3.3). base is
    Chrome's document, version and platform."""
    document, version, platform = base
    old, new = EDGE["brand"]
    kept = edge_differences(edge, chrome, "%s beside %s" % (edge["file"], chrome["file"]))
    result = copy.deepcopy(document)
    result["id"] = "edge-%s-%s" % (version, platform.lower())
    result["family"] = "edge"
    brands = [brand for brand in result["secChUaBrands"] if brand["brand"] == old]
    if len(brands) != 1:
        raise ProfileError("Chrome's sec-ch-ua does not name %s once" % old)
    brands[0]["brand"] = new
    tail = EDGE["tail"] % version
    result["userAgent"] += tail
    result["deviations"] = (
        [document["deviations"][0],
         "source: Edge's brand headers follow %s %s/%s beside %s" % (cite, RECORDINGS, edge["file"], chrome["file"]),
         "headers: the %s brand of sec-ch-ua and the user-agent's%s are derived from Chrome %s's, not recorded" %
         (new, tail, version)]
        + ["headers: %s is Chrome %s's, derived; %s" % (name, version, how) for name, how in kept]
        + document["deviations"][1:])
    return result


MAX_DEVIATIONS = 64
MAX_DEVIATION_SIZE = 256


def derive_documents(data):
    """The four documents from the stored sources, each with its accessor's name and brief, in FAMILIES' order."""
    provenance = read_provenance(data)
    excerpt = (data / EXCERPT).read_text(encoding="ascii").split("\n")
    cite = "%s %s %s" % (repository_name(provenance["repository"]), provenance["release"], provenance["commit"][:8])
    derived = {}
    results = []
    for family in FAMILIES:
        if "base" in family:
            base = derived[family["base"]]
            edge = read_recording(data / EDGE["evidence"][0])
            chrome = read_recording(data / EDGE["evidence"][1])
            document = derive_edge(base, edge, chrome, cite)
            brief = "%s %s on %s: Chrome %s's, with its own brand headers (the L7-E note, 3.3)" % (
                family["browser"], base[1], base[2], base[1])
        else:
            if family["target"] not in provenance["parts"]:
                raise ProfileError("%s names no part %s" % (PROVENANCE, family["target"]))
            (first, last), (start, end) = provenance["parts"][family["target"]]
            entry = read_entry(excerpt[start - 1:end], "%s:%d-%d" % (EXCERPT, start, end))
            if entry.get("target") != family["target"]:
                raise ProfileError("%s:%d-%d is not the entry %s" % (EXCERPT, start, end, family["target"]))
            recording = read_recording(data / family["recording"])
            citation = "source: %s %s/%s %s:%d-%d" % (cite, RECORDINGS, family["recording"], PATCH, first, last)
            document, brief, version = derive_profile(family, recording, entry, citation)
            derived[family["family"]] = (document, version, recording["os"])
        if len(document["deviations"]) > MAX_DEVIATIONS:
            raise ProfileError("%s: %d deviations" % (family["family"], len(document["deviations"])))
        for deviation in document["deviations"]:
            if len(deviation) > MAX_DEVIATION_SIZE or not all(32 <= ord(char) < 127 for char in deviation):
                raise ProfileError("%s: the deviation %r" % (family["family"], deviation))
        results.append((family["family"], brief, document))
    return results, provenance


# ---------------------------------------------------------------------------------------------------------------------
# The header
# ---------------------------------------------------------------------------------------------------------------------

WIDTH = 96          # a list or object goes on one line when it fits in this many columns past its own indent
BASE = " " * 24     # the JSON's indent inside the header, the raw string's own
PIECE_LIMIT = 8000  # MSVC refuses one string literal over 16,380 bytes (C2026): each piece stays under half of it
DELIMITER = "BL_PROFILE"

LICENCE_HEADER = """/*
 * This file is part of the swblocks-baselib library.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
"""

HEADER_TOP = LICENCE_HEADER + """
/*
 * GENERATED by scripts/impersonation/builtin_profiles.py from the stored sources in
 * src/utests/utf_baselib_h2profiles3/data/ - never edit it by hand. Change the script or the
 * sources and run its generate command: scripts/tests/test_impersonation_builtin_profiles_unit.py
 * fails until this file is byte for byte the script's output
 */

#ifndef __BL_HTTPCLIENT_IMPERSONATION_BUILTINPROFILEDOCUMENTS_H_
#define __BL_HTTPCLIENT_IMPERSONATION_BUILTINPROFILEDOCUMENTS_H_

#include <baselib/core/BaseIncludes.h>

namespace bl
{
    namespace httpclient
    {
        namespace impersonation
        {
            /*
             * The built-in browser profiles' JSON documents - notes/plans/http2-design.md 6.2 and 6.7,
             * and notes/plans/issues/l7-e-builtin-profiles-design.md
             *
             * TEXTS ONLY. This header includes nothing of the loader. BrowserProfiles.h's
             * builtInDocuments( ) hands each text to load( ), which validates it exactly as it
             * validates a supplied document (6.2), and its get( ) returns each profile by its id or
             * by its family's name
             *
             * THE SOURCE. Each text is derived from the published data (D-L7-1) of
             * %(repository)s, the maintained fork of the original
             * %(original)s, at the fork's release %(release)s, commit %(commit)s: the
             * browser's recording, and its entry in the fork's target table, which supplies what a
             * recording does not - the HEADERS priority, the cookie crumbling and the names' spelling
             * over HTTP/1.1. Each profile cites both in its first deviation. Edge's is Chrome's below
             * the headers, with its brand headers derived, and its second deviation cites the two
             * recordings which show their shape. Every value no source supplies is derived and named
             * among the deviations, each under one of the prefixes source:, tls:, http2: and headers:
             *
             * The cited files are stored unchanged, with both projects' MIT notices and their
             * provenance, as utf_baselib_h2profiles3's test data, whose data/README.md tells where
             * they came from: this header is generated from them, and that module's match check
             * holds each text to them as well
             *
             * Each text is split at line ends into adjacent raw string literals, which the compiler
             * joins: MSVC refuses one literal over 16,380 bytes (C2026), and every piece here is under
             * 8,000. The whitespace a piece carries is JSON's to skip
             */

            template
            <
                typename E = void
            >
            class BuiltinProfileDocumentsT FINAL
            {
                BL_DECLARE_STATIC( BuiltinProfileDocumentsT )

            public:

"""

HEADER_BOTTOM = """            };

            typedef BuiltinProfileDocumentsT<> BuiltinProfileDocuments;

        } // impersonation

    } // httpclient

} // bl

#endif /* __BL_HTTPCLIENT_IMPERSONATION_BUILTINPROFILEDOCUMENTS_H_ */
"""


def render(value, level=0):
    """JSON, four spaces a level, with each list or object on one line where it fits."""
    indent = "    " * level
    line = json.dumps(value, separators=(", ", ": "), ensure_ascii=True)
    if len(indent) + len(line) <= WIDTH or not isinstance(value, (dict, list)) or not value:
        return line
    inner = "    " * (level + 1)
    if isinstance(value, dict):
        items = [inner + json.dumps(key) + ": " + render(item, level + 1) for key, item in value.items()]
        return "{\n" + ",\n".join(items) + "\n" + indent + "}"
    items = [inner + render(item, level + 1) for item in value]
    return "[\n" + ",\n".join(items) + "\n" + indent + "]"


def pieces(text):
    """The text, indented, in pieces split at line ends, each opening with the line end after its delimiter."""
    result, current, size = [], [], 0
    for line in text.split("\n"):
        line = BASE + line
        if current and size + len(line) + 1 > PIECE_LIMIT:
            result.append(current)
            current, size = [], 0
        current.append(line)
        size += len(line) + 1
    result.append(current)
    return ["\n" + "\n".join(lines) for lines in result]


def accessor(name, brief, document):
    text = render(document)
    if json.loads(text) != document:
        raise ProfileError("%s: the rendering does not read back" % name)
    parts = pieces(text)
    if json.loads("".join(parts)) != document or ")%s\"" % DELIMITER in text:
        raise ProfileError("%s: the pieces do not read back" % name)
    lines = [
        "                /**",
        "                 * @brief " + brief,
        "                 */",
        "",
        "                static auto %s() NOEXCEPT -> const char*" % name,
        "                {",
        "                    return",
    ]
    for part in parts:
        if len(part) >= PIECE_LIMIT:
            raise ProfileError("%s: a piece of %d bytes" % (name, len(part)))
        lines.append('                        R"%s(%s)%s"' % (DELIMITER, part, DELIMITER))
    lines[-1] += ";"
    lines.append("                }")
    return "\n".join(lines)


def header_text(data):
    """The whole header, from the stored sources in data."""
    documents, provenance = derive_documents(data)
    body = "\n\n".join(accessor(name, brief, document) for name, brief, document in documents)
    text = HEADER_TOP % {"repository": repository_name(provenance["repository"]),
                         "original": repository_name(provenance["original"]),
                         "release": provenance["release"], "commit": provenance["commit"][:8]} + body + "\n" + \
        HEADER_BOTTOM
    if not all(ord(char) < 128 for char in text):
        raise ProfileError("the header is not ASCII")
    return text


# ---------------------------------------------------------------------------------------------------------------------
# The browser files: the browsers' own values beside utf_baselib_h2profiles5's vectors (the L7-H note, 3.3)
# ---------------------------------------------------------------------------------------------------------------------

BROWSER_FILE = "browser-%s.txt"

# The format is the vector files' own, which the module's cases read and write: a comment, then sections, each a line
# "[name]" and a line per value, with a blank line before each section
BROWSER_TOP = """\
# The browser's own values beside utf_baselib_h2profiles5's vectors of the built-in %(family)s profile (the L7-H note,
# 3.3): the fields of the recording the profile was derived from, from which the vector cases compute the browser's
# fingerprints, and what the recording states of them, where it states any. Written by
# scripts/impersonation/builtin_profiles.py generate from utf_baselib_h2profiles3's stored sources: never edit it by
# hand. A GREASE value, which a recording writes as GREASE, is written 0x0a0a
"""

BROWSER_STAND_IN = """\
# Edge's profile takes its TLS and HTTP/2 layers from Chrome's (the L7-E note, 3.3), so these are the values of the
# recording below, Chrome's, standing in for Edge's own
"""


def browser_sections(recording, where):
    """A recording's sections, in the browser files' order: what it is, what it states, its hello and its opening."""
    codes, http2 = recording["codes"], recording["http2"]
    numbers = [number for setting in http2["settings"] for number in setting] + [http2["window"]]
    if any(isinstance(number, bool) or not isinstance(number, int) for number in numbers):
        raise ProfileError("%s: a SETTINGS entry or the WINDOW_UPDATE of the opening is not a number" % where)
    sections = [("recording", [recording["file"]]),
                ("permutes-extensions", ["true" if recording["permutes"] else "false"])]
    sections += [(name, [recording["stated"][key]]) for key, name in STATED if key in recording["stated"]]
    sections.append(("hello.legacy-version", ["0x%04x" % codes["legacy-version"]]))
    for key in ("cipher-suites", "extensions", "supported-groups"):
        sections.append(("hello." + key, ["0x%04x" % value for value in codes[key]]))
    sections.append(("hello.ec-point-formats", ["0x%02x" % value for value in codes["ec-point-formats"]]))
    for key in ("signature-algorithms", "supported-versions"):
        sections.append(("hello." + key, ["0x%04x" % value for value in codes[key]]))
    sections.append(("hello.alpn-protocols", list(codes["alpn-protocols"])))
    sections.append(("hello.key-share-groups", ["0x%04x" % value for value in codes["key-share-groups"]]))
    sections.append(("http2.settings", ["%d:%d" % (key, value) for key, value in http2["settings"]]))
    sections.append(("http2.window-update", ["%d" % http2["window"]]))
    sections.append(("http2.pseudo-header-order", list(http2["headers"]["pseudo"])))
    return sections


def browser_files(data):
    """The four browser files from the stored sources in data, as (name, text), in FAMILIES' order. Edge's is the
    recording its profile is derived from, Chrome's, and says so."""
    recordings, files = {}, []
    for family in FAMILIES:
        name = BROWSER_FILE % family["family"]
        base = family.get("base")
        recording = recordings[base] if base else read_recording(data / family["recording"])
        recordings[family["family"]] = recording
        text = BROWSER_TOP % {"family": family["family"]}
        if base:
            text += BROWSER_STAND_IN
        for section, lines in browser_sections(recording, name):
            text += "\n[%s]\n" % section
            for line in lines:
                # an empty line would end the section, so a value which is one cannot be written
                if not line or "\n" in line:
                    raise ProfileError("%s: [%s] has a value %r, which a line cannot hold" % (name, section, line))
                text += line + "\n"
        if not all(ord(char) < 128 for char in text):
            raise ProfileError("%s is not ASCII" % name)
        files.append((name, text))
    return files


# ---------------------------------------------------------------------------------------------------------------------
# The import: the clone is read as files, and nothing in it runs
# ---------------------------------------------------------------------------------------------------------------------

COMMIT = re.compile(r"[0-9a-f]{40}\Z")
RELEASE = re.compile(r"[A-Za-z0-9._-]+\Z")


def clone_path(clone, relative):
    """A regular file inside the clone: one which is a link, or which resolves outside it, stops the import, since the
    clone is untrusted and only its own files may be copied into the data directory."""
    path = clone / relative
    resolved = path.resolve()
    if path.is_symlink() or not resolved.is_file() or clone.resolve() not in resolved.parents:
        raise ProfileError("%s: %s is not a regular file inside the clone" % (clone, relative))
    return resolved


def clone_bytes(clone, relative):
    return clone_path(clone, relative).read_bytes()


def clone_text(clone, relative):
    return clone_bytes(clone, relative).decode("ascii")


def head_commit(clone):
    """The commit the clone's HEAD names, read from .git's files."""
    if not (clone / ".git").is_dir():
        raise ProfileError("%s has no .git directory" % clone)
    head = clone_text(clone, ".git/HEAD").strip()
    commit = head
    if head.startswith("ref: "):
        ref = head[len("ref: "):]
        if not ref.startswith("refs/") or ".." in ref:
            raise ProfileError("%s: HEAD names %r" % (clone, ref))
        commit = packed_refs(clone).get(ref)
        if (clone / ".git" / ref).is_file():
            commit = clone_text(clone, ".git/" + ref).strip()
    if commit is None or not COMMIT.match(commit):
        raise ProfileError("%s: HEAD names no commit" % clone)
    return commit


def packed_refs(clone):
    """packed-refs, each ref to the commit it names - a peeled line naming the commit of an annotated tag."""
    refs, last = {}, None
    if not (clone / ".git" / "packed-refs").is_file():
        return refs
    lines = clone_text(clone, ".git/packed-refs").splitlines()
    if lines and lines[0].startswith("#") and "fully-peeled" not in lines[0]:
        raise ProfileError("%s: packed-refs is not fully peeled, so a tag cannot be told from its commit" % clone)
    for line in lines:
        if line.startswith("#"):
            continue
        if line.startswith("^") and last is not None:
            refs[last] = line[1:]
            continue
        commit, _, ref = line.partition(" ")
        refs[ref] = commit
        last = ref
    return refs


def tagged_commit(clone, release):
    """The commit the release's tag names; a loose tag is taken only where it names the HEAD itself."""
    if not RELEASE.match(release):
        raise ProfileError("the release %r" % release)
    ref = "refs/tags/" + release
    if (clone / ".git" / ref).is_file():
        return clone_text(clone, ".git/" + ref).strip()
    commit = packed_refs(clone).get(ref)
    if commit is None:
        raise ProfileError("%s has no tag %s" % (clone, release))
    return commit


def lines_of(data):
    """The lines of data, each with its line end, numbered as an editor numbers them: only a line feed ends one."""
    lines = data.split(b"\n")
    return [line + b"\n" for line in lines[:-1]] + ([lines[-1]] if lines[-1] else [])


def bare(line):
    return line.rstrip(b"\r\n").decode("ascii", "replace")


def entry_span(lines, target):
    """The 1-based lines of the target's entry in the patch."""
    marker = '+    .target = "%s",' % target
    found = [index for index, line in enumerate(lines) if bare(line) == marker]
    if len(found) != 1:
        raise ProfileError("%s: the entry %s %s" % (PATCH, target, "is missing" if not found else "is there twice"))
    first = found[0]
    while first >= 0 and bare(lines[first]) != "+  {":
        first -= 1
    last = found[0]
    while last < len(lines) and bare(lines[last]) != "+  },":
        last += 1
    if first < 0 or last == len(lines) or any(bare(lines[index]) == "+  {" for index in range(first + 1, last)):
        raise ProfileError("%s: the entry %s has no bounds" % (PATCH, target))
    return first + 1, last + 1


def struct_span(lines):
    marker = "+struct %s {" % STRUCT
    found = [index for index, line in enumerate(lines) if bare(line) == marker]
    if len(found) != 1:
        raise ProfileError("%s: the struct %s" % (PATCH, STRUCT))
    last = found[0]
    while last < len(lines) and bare(lines[last]) != "+};":
        last += 1
    if last == len(lines):
        raise ProfileError("%s: the struct %s has no end" % (PATCH, STRUCT))
    return found[0] + 1, last + 1


def import_release(clone, release, data, original_licence=None, original_commit=None):
    """Store the release's cited files in data, with the original project's licence and PROVENANCE; returns the names
    written. The original's licence is the file given, downloaded at the commit given - or, given none, the one an
    earlier import stored, carried over once it is checked against PROVENANCE."""
    commit = head_commit(clone)
    if tagged_commit(clone, release) != commit:
        raise ProfileError("%s: HEAD is not the release %s" % (clone, release))
    names = [family["recording"] for family in FAMILIES if "recording" in family] + list(EDGE["evidence"])
    files = [(name, "%s/%s" % (RECORDINGS, name), clone_bytes(clone, "%s/%s" % (RECORDINGS, name))) for name in names]
    files.append((LICENCE, LICENCE, clone_bytes(clone, LICENCE)))

    patch = clone_bytes(clone, PATCH)
    lines = lines_of(patch)
    spans = [(family["target"], entry_span(lines, family["target"])) for family in FAMILIES if "target" in family]
    spans.append((STRUCT, struct_span(lines)))
    excerpt, parts, at = [], [], 1
    for label, (first, last) in spans:
        excerpt += lines[first - 1:last]
        parts.append("part: %s %d-%d %d-%d" % (label, first, last, at, at + last - first))
        at += last - first + 1
    excerpt = b"".join(excerpt)
    if not all(byte < 128 for byte in excerpt):
        raise ProfileError("%s: the excerpt is not ASCII" % PATCH)
    files.append((EXCERPT, PATCH, excerpt))

    if original_licence is not None:
        if original_commit is None or not COMMIT.match(original_commit):
            raise ProfileError("the original project's licence needs the commit it was downloaded at, in full")
        original = (original_licence.read_bytes(), original_commit)
    else:
        original = stored_original(data)
    if not all(byte < 128 for byte in original[0]):
        raise ProfileError("the original project's licence is not ASCII")

    old = set()
    if (data / PROVENANCE).is_file():
        old = set(name for name, _, _ in read_provenance_names(data))
    provenance = [
        "# The sources of the library's built-in browser profiles, unchanged: a release of %s, the" %
        repository_name(UPSTREAM),
        "# maintained fork of curl-impersonate, and the original project's licence. Written by",
        "# scripts/impersonation/builtin_profiles.py import, never by hand; README.md here tells where the files came",
        "# from and under which licences, and notes/plans/issues/l7-e-builtin-profiles-design.md 3.8 why they are here.",
        "# A file line: the name here, the path in the release, and the sha256 of the file here; an original-file line",
        "# the same for the original project at original-commit. The patch line: its path, its sha256 and its line",
        "# count. A part line: an entry of the target table, or the struct of its fields, with its lines in the patch",
        "# and in %s." % EXCERPT,
        "repository: %s" % UPSTREAM,
        "release: %s" % release,
        "commit: %s" % commit,
        "original: %s" % ORIGINAL,
        "original-commit: %s" % original[1],
        "licence: MIT - the fork's in %s, and the original project's in %s" % (LICENCE, ORIGINAL_LICENCE),
    ]
    provenance += ["file: %s %s %s" % (name, path, sha256(content)) for name, path, content in files]
    provenance.append("original-file: %s %s %s" % (ORIGINAL_LICENCE, LICENCE, sha256(original[0])))
    provenance.append("patch: %s %s %d" % (PATCH, sha256(patch), len(lines)))
    provenance += parts

    data.mkdir(parents=True, exist_ok=True)
    written = []
    for name, _, content in files + [(ORIGINAL_LICENCE, LICENCE, original[0])]:
        (data / name).write_bytes(content)
        written.append(name)
    (data / PROVENANCE).write_bytes(("\n".join(provenance) + "\n").encode("ascii"))
    written.append(PROVENANCE)
    for name in sorted(old - set(written)):
        (data / name).unlink()
    return written


def stored_original(data):
    """The original project's licence an earlier import stored, and its commit, checked against PROVENANCE."""
    try:
        provenance = read_provenance(data)
    except (ProfileError, OSError) as error:
        raise ProfileError("no stored original licence to carry over (%s): give --original-licence and "
                           "--original-commit" % error)
    if [name for name, _, _ in provenance["original-files"]] != [ORIGINAL_LICENCE]:
        raise ProfileError("%s names no %s" % (PROVENANCE, ORIGINAL_LICENCE))
    return (data / ORIGINAL_LICENCE).read_bytes(), provenance["original-commit"]


def read_provenance_names(data):
    """The file lines of an existing PROVENANCE, unchecked: the import replaces what they name."""
    names = []
    for line in (data / PROVENANCE).read_text(encoding="ascii").splitlines():
        key, _, rest = line.partition(": ")
        if key in ("file", "original-file"):
            fields = rest.split()
            if len(fields) == 3 and "/" not in fields[0] and "\\" not in fields[0] and fields[0] not in ("", ".", ".."):
                names.append(tuple(fields))
    return names


# ---------------------------------------------------------------------------------------------------------------------
# The commands
# ---------------------------------------------------------------------------------------------------------------------

def main(argv=None):
    description = " ".join(__doc__.strip().split("\n\n")[0].split())
    parser = argparse.ArgumentParser(prog="builtin_profiles.py", description=description)
    commands = parser.add_subparsers(dest="command", required=True)
    store = commands.add_parser("import", help="store a curl-impersonate release's cited files in the data directory")
    store.add_argument("--release", required=True, help="the release's tag, which the clone's HEAD must be")
    store.add_argument("--data", default=str(DATA), help="the data directory (default: utf_baselib_h2profiles3's)")
    store.add_argument("--original-licence", help="lwthiker/curl-impersonate's LICENSE, downloaded at --original-commit "
                       "(default: the one an earlier import stored)")
    store.add_argument("--original-commit", help="the full commit of lwthiker/curl-impersonate it was downloaded at")
    store.add_argument("clone", help="a clone of lexiforest/curl-impersonate with the release checked out")
    for name, text in (("generate", "write the header and the browser files from the stored sources"),
                       ("check", "exit 1 unless the header and the browser files are what generate would write")):
        command = commands.add_parser(name, help=text)
        command.add_argument("--data", default=str(DATA), help="the data directory (default: utf_baselib_h2profiles3's)")
        command.add_argument("--header", default=str(HEADER), help="the header (default: the library's)")
        command.add_argument("--browser-files", default=str(BROWSER_FILES),
                             help="the browser files' directory (default: utf_baselib_h2profiles5's data directory)")
    args = parser.parse_args(argv)
    try:
        if args.command == "import":
            licence = Path(args.original_licence) if args.original_licence else None
            for name in import_release(Path(args.clone), args.release, Path(args.data), licence, args.original_commit):
                print("wrote %s" % (Path(args.data) / name))
            return 0
        # every file is derived before any is written, so that a source the script stops on changes none of them
        files = [(Path(args.header), header_text(Path(args.data)))]
        files += [(Path(args.browser_files) / name, text) for name, text in browser_files(Path(args.data))]
        if args.command == "generate":
            Path(args.browser_files).mkdir(parents=True, exist_ok=True)
            for path, text in files:
                path.write_bytes(text.encode("ascii"))
                print("wrote %s" % path)
        else:
            different = False
            for path, text in files:
                # a checkout which converts line ends converts these too: what is committed ends its lines LF
                if not path.is_file() or path.read_bytes().replace(b"\r\n", b"\n") != text.encode("ascii"):
                    print("%s is not what generate writes from %s" % (path, args.data))
                    different = True
                else:
                    print("%s is what generate writes" % path)
            if different:
                return 1
    except (ProfileError, OSError, UnicodeError, yaml.YAMLError) as error:
        print("Error: %s" % error)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
