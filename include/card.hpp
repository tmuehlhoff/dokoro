#ifndef DOKORO_CARD_HPP
#define DOKORO_CARD_HPP

#include <array>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace doko {

//------------------------------------------------------------------------------
// Card codes (Doppelkopf deck, 48 cards = 24 unique cards x 2 copies)
// Rank order used for encoding: 9, 10, B(=Jack/Bube), D(=Queen/Dame),
// K(=King/König), A(=Ace/Ass).
//------------------------------------------------------------------------------
enum class Suit : uint8_t { KREUZ = 0, PIK, HERZ, KARO }; // C, S, H, D
enum class Rank : uint8_t { NINE = 0, TEN, BUBE, DAME, KOENIG, ASS };

inline constexpr char RANK_CHARS[6] = {'9', '1', 'B', 'D', 'K', 'A'};
inline constexpr char SUIT_CHARS[4] = {'C', 'S', 'H', 'D'};

// Human-readable German names.
inline constexpr char const *SUIT_NAMES[4] = {
    "KREUZ", "PIK", "HERZ", "KARO"};
inline constexpr char const *RANK_NAMES[6] = {
    "NEUN", "ZEHN", "BUBE", "DAME", "KOENIG", "ASS"};

// A single Doppelkopf card. Two physical copies of each code exist in the deck.
struct Card {
    Suit suit = Suit::KREUZ;
    Rank rank = Rank::NINE;

    constexpr Card() = default;
    constexpr Card(Suit s, Rank r) : suit(s), rank(r) {}

    // Canonical two-letter code, e.g. "10H", "AC", "QC"-style -> "DC" for Dame
    // of Clubs, "9C", "AH", etc.
    [[nodiscard]] std::string code() const;

    [[nodiscard]] std::string short_name() const;   // e.g. "10 of Hearts"
    [[nodiscard]] std::string german_name() const;  // e.g. "Zehn von Herz"

    [[nodiscard]] bool operator==(Card const &) const = default;
    [[nodiscard]] bool operator!=(Card const &) const = default;
    [[nodiscard]] bool operator<(Card const &) const = default;
    [[nodiscard]] bool operator>(Card const &) const = default;

    [[nodiscard]] std::size_t index() const; // 0..23 unique-card index
};

// Parse a two-letter code like "10H", "AC", "DC", "9C". Returns nullopt on
// invalid input.
[[nodiscard]] std::optional<Card> parse_card(std::string_view code);

// Full deck: 48 cards = every unique card present twice.
[[nodiscard]] std::vector<Card> full_deck();

// 24 unique codes (one of each), in canonical order.
[[nodiscard]] std::vector<Card> unique_deck();

// Card value in Augen (points) for trick scoring.
[[nodiscard]] int card_points(Card c);

} // namespace doko

#endif // DOKORO_CARD_HPP
