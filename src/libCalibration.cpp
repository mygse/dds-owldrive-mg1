/* Calibration — NBT Evo HMI plugin (bmw::PluginApp). A static, full-screen 1440x540 coordinate ruler
 * used to MEASURE the real usable pixel box at the car (2026-11-27 at-car finding: native layouts clipped
 * at x~1375 / y~445 but x=1320 was visible -> not a clean 1280 revert; phone photos disagreed).
 *
 * Every label is STATIC text declared in Calibration.xml (no models, no gateway, no worker thread), so
 * this .so exists only to provide pluginAppInfo for the framework loader. Nothing reads any ECU; nothing
 * is written anywhere. Rendering/clipping is observed at the car (CAR-VERIFY). */
#include "plugin_factory.h"

class Calibration : public bmw::PluginApp {
public:
    Calibration(bmw::IDispatcher &d, bmw::BasicString<char> name, unsigned maj, unsigned min,
                bmw::RHMIInterfaceVersion v, const bmw::Bundle &cfg, const bmw::Bundle &res)
        : PluginApp(d, name, maj, min, v, cfg, res) {}
    virtual ~Calibration() {}
    virtual bool onInit() { return true; }       /* nothing to wire: all labels are static in the XML */
    virtual bool onFinalize() { return true; }
};

extern "C" {
__attribute__((visibility("default")))
PluginAppInfo pluginAppInfo = {1, "Calibration", "OwlDrive", 1,
                              create_app<Calibration>, destroy_app};
}
