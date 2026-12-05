/* health_units.h - the control units Health Owl asks for stored faults (OwlDrive, 2026-12-05).
 *
 * Until 2026-12-05 this was the fixed list of the 23 units of the development car. It is now a CANDIDATE list for
 * the NBT Evo generation (G11/G12, G30/G31/G32, G01/G02 ...): addresses and names are the diagnostic groups BMW's own
 * workshop data lists for that platform. A car only has some of them; the scan remembers which ones answered
 * (units.prefs beside the app) and afterwards asks only those. Shared by the scanner (health_data.c), the native
 * report, the full-screen plugin and the renderer (build/fs/fs_screens.c includes it as ../src/health_units.h).
 *
 * Order matters only for the display; the first four also get the identity read in the native report. */
#ifndef HEALTH_UNITS_H
#define HEALTH_UNITS_H

enum { HU_N = 39 };

static const unsigned char HU_ADDR[HU_N] = {
    0x12, 0x18, 0x29, 0x60, 0x10, 0x40, 0x01, 0x19, 0x5E, 0x43, 0x44, 0x0D, 0x78, 0x6D, 0x63, 0x67, 0x61, 0x56, 0x76, 0x30,
    0x22, 0x06, 0x2C,
    /* not on the development car */
    0x6E, 0x69, 0x6A, 0x7B, 0x5D, 0x21, 0x08, 0x23, 0x2B, 0x39, 0x4F, 0x65, 0x1B, 0x2E, 0x14, 0x3A };

/* short name for a tile of the full-screen page (at most 7 characters) */
static const char *const HU_SHORT[HU_N] = {
    "DME", "EGS", "DSC", "KOMBI", "ZGW", "BDC", "ACSM", "LMV", "GWS", "FLM L", "FLM R", "HKFM", "IHKA", "SEAT D", "HU", "ZBE",
    "TEL", "FZD", "VDP", "EPS", "SAS", "ICAM", "PMA",
    "SEAT P", "SEAT RL", "SEAT RR", "HKA", "KAFAS", "RADAR", "LCW", "SAS 2", "HSR", "VIP", "LEM", "ELV", "CPM", "PCU", "LIM", "EME" };

/* plain name, upper case (full-screen detail panel) */
static const char *const HU_LONG[HU_N] = {
    "ENGINE", "TRANSMISSION", "STABILITY CONTROL", "INSTRUMENT CLUSTER", "GATEWAY", "BODY", "AIRBAG", "TRANSFER CASE",
    "GEAR SELECTOR", "HEADLIGHT LEFT", "HEADLIGHT RIGHT", "TAILGATE", "CLIMATE", "SEAT DRIVER", "HEAD UNIT",
    "IDRIVE CONTROLLER", "TELEMATICS", "ROOF PANEL", "VERTICAL DYNAMICS", "STEERING", "DRIVER ASSISTANCE", "CAMERA",
    "PARKING",
    "SEAT PASSENGER", "SEAT REAR LEFT", "SEAT REAR RIGHT", "REAR CLIMATE", "FRONT CAMERA", "FRONT RADAR",
    "LANE CHANGE WARNING", "DRIVER ASSISTANCE 2", "REAR STEERING", "VIRTUAL INTEGRATION", "LIGHT EFFECTS",
    "STEERING COLUMN", "CPM", "POWER CONTROL", "CHARGING", "ELECTRIC MACHINE" };

/* name for the native text report */
static const char *const HU_REPORT[HU_N] = {
    "Engine (DME)", "Trans (EGS)", "Stability (DSC)", "Cluster (KOMBI)", "Gateway (ZGW)", "Body (BDC)", "Airbag (ACSM)",
    "Transfer case (LMV)", "Gear sel (GWS)", "Headlight L", "Headlight R", "Tailgate (HKFM)", "Climate (IHKA)",
    "Seat driver", "Head unit", "iDrive (ZBE)", "Telematics", "Roof (FZD)", "Dampers (VDP)", "Steering (EPS)",
    "Assistance (SAS)", "Camera (ICAM)", "Parking (PMA)",
    "Seat passenger", "Seat rear L", "Seat rear R", "Rear climate", "Front camera", "Front radar", "Lane change",
    "Assistance 2", "Rear steering", "VIP", "Light effects", "Steering column", "CPM", "Power control", "Charging",
    "Electric machine" };

#endif
