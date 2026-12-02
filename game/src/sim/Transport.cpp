#include "Transport.hpp"

#include <algorithm>
#include <cmath>

#include <pugixml.hpp>

#include "afl/core/Error.hpp"

namespace afl::game::sim {

Transport Transport::load(const std::filesystem::path& file) {
    pugi::xml_document doc;
    if (auto result = doc.load_file(file.c_str()); !result) {
        fail("Tuning illisible : " + file.string() + " (" + result.description() + ")");
    }
    Transport t;
    const auto app = doc.child("Transport").child("RideApp");
    t.appName = app.attribute("name").as_string("Cab");
    t.rounding = std::max<long long>(1, app.attribute("rounding").as_llong(50));
    t.pickupMinMinutes = app.attribute("pickup_min").as_int(2);
    t.pickupMaxMinutes = std::max(t.pickupMinMinutes, app.attribute("pickup_max").as_int(8));
    for (auto c : app.children("Class")) {
        RideClass r;
        r.id = c.attribute("id").as_string();
        r.vehicle = c.attribute("vehicle").as_string("taxi");
        r.base = c.attribute("base").as_llong(r.base);
        r.perKm = c.attribute("per_km").as_llong(r.perKm);
        r.perMinute = c.attribute("per_minute").as_llong(r.perMinute);
        r.minimum = c.attribute("minimum").as_llong(r.minimum);
        r.seats = std::max(1, c.attribute("seats").as_int(r.seats));
        r.speedKmh = std::max(1.0f, c.attribute("speed_kmh").as_float(r.speedKmh));
        t.classes.push_back(std::move(r));
    }
    if (t.classes.empty()) fail("transport.xml : aucune gamme de course (<Class>)");
    return t;
}

const RideClass* Transport::find(const std::string& id) const {
    const auto it = std::ranges::find(classes, id, &RideClass::id);
    return it != classes.end() ? &*it : nullptr;
}

RideQuote Transport::quote(const RideClass& ride, double km, int passengers) const {
    RideQuote q;
    q.km = std::max(0.0, km);
    q.minutes = std::max(1, static_cast<int>(std::ceil(q.km / ride.speedKmh * 60.0)));
    q.vehicles = std::max(1, (std::max(passengers, 1) + ride.seats - 1) / ride.seats);
    const double raw = static_cast<double>(ride.base) + static_cast<double>(ride.perKm) * q.km +
                       static_cast<double>(ride.perMinute) * q.minutes;
    long long perVehicle = std::max(ride.minimum, static_cast<long long>(std::ceil(raw)));
    perVehicle = (perVehicle + rounding - 1) / rounding * rounding;
    q.price = perVehicle * q.vehicles;
    return q;
}

int Transport::pickupMinutes(unsigned seed) const {
    const int span = pickupMaxMinutes - pickupMinMinutes + 1;
    const unsigned mixed = seed * 2654435761u;
    return pickupMinMinutes + static_cast<int>((mixed >> 16) % static_cast<unsigned>(span));
}

} // namespace afl::game::sim
