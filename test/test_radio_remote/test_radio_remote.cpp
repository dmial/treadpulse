// The treadmill's radio remote: packets recorded from a Merach W50 remote with
// a Mac on 2026-12-06 (three presses of each button, in order).
#include <unity.h>

#include <cstring>
#include <vector>

#include "radio_remote.h"

using radioremote::Button;
using radioremote::Packet;

namespace {

// The remote's manufacturer data as the stack gives it: company id 0xFFFF
// first, then the 15-byte packet.
std::vector<uint8_t> data(std::vector<uint8_t> packet) {
    packet.insert(packet.begin(), {0xFF, 0xFF});
    return packet;
}

Packet parsed(const std::vector<uint8_t>& packet) {
    const std::vector<uint8_t> d = data(packet);
    Packet p;
    TEST_ASSERT_TRUE(radioremote::parse(d.data(), d.size(), p));
    return p;
}

void assertSame(const std::vector<uint8_t>& expected, const Packet& p) {
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected.data(), p.bytes, radioremote::kPacketSize);
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_each_button_and_its_counter() {
    struct Case {
        std::vector<uint8_t> packet;
        Button button;
        uint8_t counter;
    };
    const Case cases[] = {
        {{0xab, 0x51, 0x51, 0x55, 0x45, 0x45, 0x55, 0x45, 0x11, 0x10, 0x0a, 0x39, 0xa0, 0x01, 0x07}, Button::PlayPause, 26},
        {{0xab, 0x51, 0x51, 0x57, 0x45, 0x45, 0x55, 0x45, 0x11, 0x15, 0x08, 0x9c, 0x50, 0x80, 0x06}, Button::SpeedUp, 29},
        {{0xab, 0x55, 0x55, 0x55, 0x45, 0x45, 0x55, 0x45, 0x15, 0x01, 0x20, 0x39, 0xa0, 0x01, 0x07}, Button::SpeedDown, 33},
        {{0xab, 0x55, 0x55, 0x55, 0x45, 0x44, 0x55, 0x44, 0x15, 0x04, 0x20, 0xe4, 0x82, 0x04, 0x01}, Button::InclineUp, 36},
        {{0xab, 0x51, 0x51, 0x5d, 0x45, 0x44, 0x5d, 0x44, 0x11, 0x00, 0x28, 0x39, 0xa0, 0x01, 0x07}, Button::InclineDown, 40},
        {{0xab, 0x51, 0x51, 0x57, 0x45, 0x44, 0x55, 0x44, 0x11, 0x04, 0x28, 0xc9, 0x05, 0x08, 0x02}, Button::Stop, 44},
    };
    for (const Case& c : cases) {
        const Packet p = parsed(c.packet);
        TEST_ASSERT_EQUAL(static_cast<int>(c.button), static_cast<int>(radioremote::button(p)));
        TEST_ASSERT_EQUAL(c.counter, radioremote::counter(p));
    }
}

void test_the_first_press_after_switching_buttons_is_unknown() {
    // "- incline" right after "+ incline": half of each.
    const Packet p = parsed({0xab, 0x55, 0x51, 0x55, 0x45, 0x44, 0x5d, 0x44, 0x15, 0x05, 0x22, 0xe4, 0x82, 0x04, 0x01});
    TEST_ASSERT_EQUAL(static_cast<int>(Button::Unknown), static_cast<int>(radioremote::button(p)));
    TEST_ASSERT_EQUAL(39, radioremote::counter(p));
}

void test_made_packets_match_the_remote() {
    // Play #26 with k = 0, #27 with k = 4, #28 with k = 2.
    assertSame({0xab, 0x51, 0x51, 0x55, 0x45, 0x45, 0x55, 0x45, 0x11, 0x10, 0x0a, 0x39, 0xa0, 0x01, 0x07},
               radioremote::make(Button::PlayPause, 26));
    assertSame({0xab, 0x51, 0x51, 0x55, 0x45, 0x45, 0x55, 0x45, 0x11, 0x11, 0x0a, 0x93, 0x0a, 0x10, 0x03},
               radioremote::make(Button::PlayPause, 27, 4));
    assertSame({0xab, 0x51, 0x51, 0x55, 0x45, 0x45, 0x55, 0x45, 0x11, 0x14, 0x08, 0x4e, 0x28, 0x40, 0x05},
               radioremote::make(Button::PlayPause, 28, 2));
    // Stop #43 with k = 3; + speed #29 with k = 1; + incline #36 with k = 6.
    assertSame({0xab, 0x51, 0x51, 0x57, 0x45, 0x44, 0x55, 0x44, 0x11, 0x01, 0x2a, 0x27, 0x14, 0x20, 0x04},
               radioremote::make(Button::Stop, 43, 3));
    assertSame({0xab, 0x51, 0x51, 0x57, 0x45, 0x45, 0x55, 0x45, 0x11, 0x15, 0x08, 0x9c, 0x50, 0x80, 0x06},
               radioremote::make(Button::SpeedUp, 29, 1));
    assertSame({0xab, 0x55, 0x55, 0x55, 0x45, 0x44, 0x55, 0x44, 0x15, 0x04, 0x20, 0xe4, 0x82, 0x04, 0x01},
               radioremote::make(Button::InclineUp, 36, 6));
}

void test_the_counter_round_trips_over_its_whole_range() {
    for (int n = 0; n < 256; ++n) {
        const Packet p = radioremote::make(Button::PlayPause, static_cast<uint8_t>(n));
        TEST_ASSERT_EQUAL(n, radioremote::counter(p));
        TEST_ASSERT_EQUAL(static_cast<int>(Button::PlayPause), static_cast<int>(radioremote::button(p)));
    }
}

void test_a_press_is_repeated_with_another_counter() {
    // "- incline" #39 right after "+ incline": a mix, not in the table.
    const Packet mix = parsed({0xab, 0x55, 0x51, 0x55, 0x45, 0x44, 0x5d, 0x44, 0x15, 0x05, 0x22, 0xe4, 0x82, 0x04, 0x01});
    const Packet again = radioremote::withCounter(mix, 200);
    TEST_ASSERT_EQUAL(200, radioremote::counter(again));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(mix.bytes, again.bytes, 9);           // ab and h1..h8
    TEST_ASSERT_EQUAL_HEX8_ARRAY(mix.bytes + 11, again.bytes + 11, 4);  // the tail
    // A recorded press with its own counter is itself.
    const Packet play = parsed({0xab, 0x51, 0x51, 0x55, 0x45, 0x45, 0x55, 0x45, 0x11, 0x11, 0x0a, 0x93, 0x0a, 0x10, 0x03});
    assertSame({0xab, 0x51, 0x51, 0x55, 0x45, 0x45, 0x55, 0x45, 0x11, 0x11, 0x0a, 0x93, 0x0a, 0x10, 0x03},
               radioremote::withCounter(play, 27));
    // Bits outside the counter stay, should another remote use them.
    Packet odd = play;
    odd.bytes[9] |= 0x80;
    odd.bytes[10] |= 0x01;
    const Packet oddAgain = radioremote::withCounter(odd, 0);
    TEST_ASSERT_EQUAL_HEX8(0x80, oddAgain.bytes[9]);
    TEST_ASSERT_EQUAL_HEX8(0x01, oddAgain.bytes[10]);
}

void test_other_manufacturer_data_is_not_the_remote() {
    Packet p;
    // A gadget nearby with company 0xFFFF too (heard as "A2345_EDFA").
    const std::vector<uint8_t> gadget = {0xFF, 0xFF, 0x01, 0x7c, 0xe9, 0x13, 0x1f, 0xed, 0xfa,
                                         0x00, 0xb4, 0x02, 0x56, 0x38, 0x56};
    TEST_ASSERT_FALSE(radioremote::parse(gadget.data(), gadget.size(), p));
    std::vector<uint8_t> apple = data({0xab, 0x51, 0x51, 0x55, 0x45, 0x45, 0x55, 0x45, 0x11, 0, 0, 0x39, 0xa0, 0x01, 7});
    apple[0] = 0x4C;
    apple[1] = 0x00;
    TEST_ASSERT_FALSE(radioremote::parse(apple.data(), apple.size(), p));
    const std::vector<uint8_t> shortData = {0xFF, 0xFF, 0xab, 0x51};
    TEST_ASSERT_FALSE(radioremote::parse(shortData.data(), shortData.size(), p));
}

void test_the_packet_is_found_in_a_raw_advertisement() {
    // Flags, then the manufacturer data: len 0x12 = type + company + 15 bytes.
    std::vector<uint8_t> adv = {0x02, 0x01, 0x06, 0x12, 0xFF, 0xFF, 0xFF};
    const Packet play = radioremote::make(Button::PlayPause, 5);
    adv.insert(adv.end(), play.bytes, play.bytes + radioremote::kPacketSize);
    TEST_ASSERT_EQUAL(7, radioremote::findPacket(adv.data(), adv.size()));

    // Without flags it starts at 4.
    const std::vector<uint8_t> bare(adv.begin() + 3, adv.end());
    TEST_ASSERT_EQUAL(4, radioremote::findPacket(bare.data(), bare.size()));

    // Someone else's data, or a length running past the end: none.
    const std::vector<uint8_t> other = {0x02, 0x01, 0x06, 0x05, 0xFF, 0x4C, 0x00, 0x01, 0x02};
    TEST_ASSERT_EQUAL(-1, radioremote::findPacket(other.data(), other.size()));
    const std::vector<uint8_t> broken = {0x02, 0x01, 0x06, 0x30, 0xFF, 0xFF, 0xFF};
    TEST_ASSERT_EQUAL(-1, radioremote::findPacket(broken.data(), broken.size()));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_each_button_and_its_counter);
    RUN_TEST(test_the_first_press_after_switching_buttons_is_unknown);
    RUN_TEST(test_made_packets_match_the_remote);
    RUN_TEST(test_the_counter_round_trips_over_its_whole_range);
    RUN_TEST(test_a_press_is_repeated_with_another_counter);
    RUN_TEST(test_other_manufacturer_data_is_not_the_remote);
    RUN_TEST(test_the_packet_is_found_in_a_raw_advertisement);
    return UNITY_END();
}
