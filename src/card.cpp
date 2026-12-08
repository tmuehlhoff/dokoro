#include "card.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

namespace doko {

std::string Card::code() const {
    const char *rank_str = nullptr;
    switch (rank) {
        case Rank::NINE: rank_str = "9"; break;
        case Rank::TEN: rank_str = "10"; break;
        case Rank::BUBE: rank_str = "B"; break;
        case Rank::DAME: rank_str = "D"; break;
        case Rank::KOENIG: rank_str = "K"; break;
        case Rank::ASS: rank_str = "A"; break;
    }
    return std::string(rank_str) + SUIT_CHARS[static_cast<std::size_t>(suit)];
}

std::string Card::short_name() const {
    return std::string(RANK_NAMES[static_cast<std::size_t>(rank)]) + " of " +
           std::string(SUIT_NAMES[static_cast<std::size_t>(suit)]);
}

std::string Card::german_name() const {
    return std::string(RANK_NAMES[static_cast<std::size_t>(rank)]) + " von " +
           std::string(SUIT_NAMES[static_cast<std::size_t>(suit)]);
}

std::size_t Card::index() const {
    return static_cast<std::size_t>(suit) * 6 +
           static_cast<std::size_t>(rank);
}

std::optional<Card> parse_card(std::string_view code) {
    if (code.size() < 2) return std::nullopt;
    // Normalize: uppercase, strip whitespace.
    std::string s;
    s.reserve(code.size());
    for (char c : code) {
        if (!std::isspace(static_cast<unsigned char>(c)))
            s.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    if (s.size() < 2) return std::nullopt;

    if (s.size() < 2) return std::nullopt;
    std::string rank_str = s.substr(0, s.size() - 1); // everything but the suit
    char suit_ch = s.back(); // last char is the suit (handles "10H" etc.)

    static constexpr char const *RANK_STRS[6] = {"9", "10", "B", "D", "K", "A"};

    Rank rank = Rank::NINE;
    bool rank_ok = false;
    for (int i = 0; i < 6; ++i) {
        if (rank_str == RANK_STRS[i]) {
            rank = static_cast<Rank>(i);
            rank_ok = true;
            break;
        }
    }
    if (!rank_ok) return std::nullopt;

    Suit suit = Suit::KREUZ;
    bool suit_ok = false;
    for (int i = 0; i < 4; ++i) {
        if (SUIT_CHARS[i] == suit_ch) {
            suit = static_cast<Suit>(i);
            suit_ok = true;
            break;
        }
    }
    if (!suit_ok) return std::nullopt;

    return Card{suit, rank};
}

std::vector<Card> full_deck() {
    std::vector<Card> deck;
    deck.reserve(48);
    for (int s = 0; s < 4; ++s)
        for (int r = 0; r < 6; ++r)
            for (int copy = 0; copy < 2; ++copy)
                deck.emplace_back(static_cast<Suit>(s), static_cast<Rank>(r));
    return deck;
}

std::vector<Card> unique_deck() {
    std::vector<Card> deck;
    deck.reserve(24);
    for (int s = 0; s < 4; ++s)
        for (int r = 0; r < 6; ++r)
            deck.emplace_back(static_cast<Suit>(s), static_cast<Rank>(r));
    return deck;
}

int card_points(Card c) {
    switch (c.rank) {
        case Rank::ASS: return 11;
        case Rank::TEN: return 10;
        case Rank::KOENIG: return 4;
        case Rank::DAME: return 3;
        case Rank::BUBE: return 2;
        case Rank::NINE: return 0;
    }
    return 0;
}

} // namespace doko
