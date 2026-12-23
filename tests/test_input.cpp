#include "input/input_bindings.hpp"
#include "test_framework.hpp"

using namespace rcsc;

TEST_CASE("input: deadzone and sensitivity shaping") {
    CHECK(shapeAxis(0.05f, 0.1f, 1.0f) == 0.0f);
    CHECK_NEAR(shapeAxis(0.55f, 0.1f, 1.0f), 0.5, 1e-5);
    CHECK_NEAR(shapeAxis(-1.0f, 0.1f, 1.0f), -1.0, 1e-5);
    CHECK_NEAR(shapeAxis(0.55f, 0.1f, 4.0f), 1.0, 1e-5); // clamped
}

TEST_CASE("input: source serialization round trip") {
    for (InputSource s : {InputSource{InputSource::Kind::Key, 26}, InputSource{InputSource::Kind::PadButton, 3},
                          InputSource{InputSource::Kind::PadAxisPositive, 5}, InputSource{InputSource::Kind::PadAxisNegative, 1},
                          InputSource{}})
        CHECK(InputSource::parse(s.serialize()) == s);
    CHECK(!InputSource::parse("garbage").isSet());
}

TEST_CASE("input: bindings save and load") {
    InputBindings b = InputBindings::defaults(LayoutPreset::Flipped);
    b.axis(AxisAction::Roll).deadzone = 0.3f;
    b.button(ButtonAction::Fire).primary = {InputSource::Kind::PadButton, 7};
    IniFile ini;
    b.save(ini);
    InputBindings loaded = InputBindings::load(ini);
    CHECK_NEAR(loaded.axis(AxisAction::Roll).deadzone, 0.3, 1e-5);
    CHECK(loaded.axis(AxisAction::Throttle).padAxis == b.axis(AxisAction::Throttle).padAxis);
    CHECK(loaded.button(ButtonAction::Fire).primary == b.button(ButtonAction::Fire).primary);
}

TEST_CASE("input: original layout puts throttle on the right stick") {
    InputBindings b = InputBindings::defaults();
    CHECK(b.axis(AxisAction::Throttle).padAxis == 3); // SDL right stick Y
    CHECK(b.axis(AxisAction::Pitch).padAxis == 1);    // left stick Y
    InputBindings f = InputBindings::defaults(LayoutPreset::Flipped);
    CHECK(f.axis(AxisAction::Throttle).padAxis == 1);
    CHECK(f.axis(AxisAction::Roll).padAxis == 2);
}

TEST_CASE("input: stick throttle is absolute, keyboard throttle is a slider") {
    InputBindings b = InputBindings::defaults();
    InputMapper mapper;
    RawInput raw;
    raw.padConnected = true;
    raw.padAxes[3] = -1.0f; // right stick fully up
    InputState s = mapper.map(raw, b, 0.02f);
    CHECK_NEAR(s.throttle, 1.0, 1e-4);
    raw.padAxes[3] = 0.0f; // centred: half throttle like the original
    s = mapper.map(raw, b, 0.02f);
    CHECK_NEAR(s.throttle, 0.5, 1e-4);

    InputMapper keyboard;
    RawInput keys;
    keys.keys.insert(26); // W
    for (int i = 0; i < 50; ++i) s = keyboard.map(keys, b, 0.02f);
    CHECK(s.throttle > 0.8f);
    keys.keys.clear();
    s = keyboard.map(keys, b, 0.02f);
    CHECK(s.throttle > 0.8f); // keeps its position
}

TEST_CASE("input: button edges") {
    InputBindings b = InputBindings::defaults();
    InputMapper mapper;
    RawInput raw;
    raw.keys.insert(40); // Return = confirm
    InputState first = mapper.map(raw, b, 0.02f);
    InputState second = mapper.map(raw, b, 0.02f);
    CHECK(first.wasPressed(ButtonAction::Confirm));
    CHECK(second.isHeld(ButtonAction::Confirm) && !second.wasPressed(ButtonAction::Confirm));
}
