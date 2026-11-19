"""Windows master volume through Core Audio (IAudioEndpointVolume), using comtypes only."""
from ctypes import POINTER, HRESULT, c_float, c_uint, c_void_p, cast
from ctypes.wintypes import BOOL, DWORD

import comtypes
from comtypes import CLSCTX_ALL, COMMETHOD, GUID, IUnknown

CLSID_MMDeviceEnumerator = GUID("{BCDE0395-E52F-467C-8E3D-C4579291692E}")
E_RENDER, E_MULTIMEDIA = 0, 1


class IAudioEndpointVolume(IUnknown):
    _iid_ = GUID("{5CDF2C82-841E-4546-9722-0CF74078229A}")
    # Only the vtable prefix that is used; order must match the Windows SDK header.
    _methods_ = (
        COMMETHOD([], HRESULT, "RegisterControlChangeNotify", (["in"], c_void_p, "pNotify")),
        COMMETHOD([], HRESULT, "UnregisterControlChangeNotify", (["in"], c_void_p, "pNotify")),
        COMMETHOD([], HRESULT, "GetChannelCount", (["out"], POINTER(c_uint), "pnChannelCount")),
        COMMETHOD([], HRESULT, "SetMasterVolumeLevel",
                  (["in"], c_float, "fLevelDB"), (["in"], POINTER(GUID), "pguidEventContext")),
        COMMETHOD([], HRESULT, "SetMasterVolumeLevelScalar",
                  (["in"], c_float, "fLevel"), (["in"], POINTER(GUID), "pguidEventContext")),
        COMMETHOD([], HRESULT, "GetMasterVolumeLevel", (["out"], POINTER(c_float), "pfLevelDB")),
        COMMETHOD([], HRESULT, "GetMasterVolumeLevelScalar", (["out"], POINTER(c_float), "pfLevel")),
        COMMETHOD([], HRESULT, "SetChannelVolumeLevel",
                  (["in"], c_uint, "nChannel"), (["in"], c_float, "fLevelDB"),
                  (["in"], POINTER(GUID), "pguidEventContext")),
        COMMETHOD([], HRESULT, "SetChannelVolumeLevelScalar",
                  (["in"], c_uint, "nChannel"), (["in"], c_float, "fLevel"),
                  (["in"], POINTER(GUID), "pguidEventContext")),
        COMMETHOD([], HRESULT, "GetChannelVolumeLevel",
                  (["in"], c_uint, "nChannel"), (["out"], POINTER(c_float), "pfLevelDB")),
        COMMETHOD([], HRESULT, "GetChannelVolumeLevelScalar",
                  (["in"], c_uint, "nChannel"), (["out"], POINTER(c_float), "pfLevel")),
        COMMETHOD([], HRESULT, "SetMute", (["in"], BOOL, "bMute"), (["in"], POINTER(GUID), "pguidEventContext")),
        COMMETHOD([], HRESULT, "GetMute", (["out"], POINTER(BOOL), "pbMute")),
    )


class IMMDevice(IUnknown):
    _iid_ = GUID("{D666063F-1587-4E43-81F1-B948E807363F}")
    _methods_ = (
        COMMETHOD([], HRESULT, "Activate",
                  (["in"], POINTER(GUID), "iid"), (["in"], DWORD, "dwClsCtx"),
                  (["in"], c_void_p, "pActivationParams"),
                  (["out"], POINTER(POINTER(IUnknown)), "ppInterface")),
    )


class IMMDeviceEnumerator(IUnknown):
    _iid_ = GUID("{A95664D2-9614-4F35-A746-DE8DB63617E6}")
    _methods_ = (
        COMMETHOD([], HRESULT, "EnumAudioEndpoints",
                  (["in"], DWORD, "dataFlow"), (["in"], DWORD, "dwStateMask"),
                  (["out"], POINTER(c_void_p), "ppDevices")),
        COMMETHOD([], HRESULT, "GetDefaultAudioEndpoint",
                  (["in"], DWORD, "dataFlow"), (["in"], DWORD, "role"),
                  (["out"], POINTER(POINTER(IMMDevice)), "ppEndpoint")),
    )


class MasterVolume:
    """Default playback device volume. Call from one thread that has run comtypes.CoInitialize()."""

    def __init__(self):
        self._endpoint = None

    def refresh(self):
        """Re-acquire the default output device (it changes when headphones are plugged in, etc.)."""
        enumerator = comtypes.CoCreateInstance(CLSID_MMDeviceEnumerator, IMMDeviceEnumerator, CLSCTX_ALL)
        device = enumerator.GetDefaultAudioEndpoint(E_RENDER, E_MULTIMEDIA)
        unknown = device.Activate(IAudioEndpointVolume._iid_, CLSCTX_ALL, None)
        self._endpoint = cast(unknown, POINTER(IAudioEndpointVolume))

    def _ep(self):
        if self._endpoint is None:
            self.refresh()
        return self._endpoint

    def get(self):
        """Returns (level 0..100, muted)."""
        ep = self._ep()
        return round(ep.GetMasterVolumeLevelScalar() * 100), bool(ep.GetMute())

    def set_level(self, level):
        level = max(0, min(100, int(level)))
        ep = self._ep()
        ep.SetMasterVolumeLevelScalar(level / 100.0, None)
        if level > 0 and ep.GetMute():
            ep.SetMute(False, None)

    def set_mute(self, muted):
        self._ep().SetMute(bool(muted), None)
