#include "doko_rules.hpp"

#include <algorithm>
#include <iostream>
#include <numeric>

namespace doko {

//==============================================================================
// TrumpTable
//==============================================================================
TrumpTable::TrumpTable(GameType type) : type_(type), normal_spiel_(type == GameType::NORMAL) {}

bool TrumpTable::is_farbsolo_trump(Card c) const {
    return c.suit == solo_suit_;
}
bool TrumpTable::is_damen_trump(Card c) const { return c.rank == Rank::DAME; }
bool TrumpTable::is_buben_trump(Card c) const { return c.rank == Rank::BUBE; }

bool TrumpTable::is_trump(Card c) const {
    switch (type_) {
        case GameType::NORMAL:
            if (c.suit == Suit::HERZ && c.rank == Rank::TEN) return true; // Dulle
            if (c.rank == Rank::DAME || c.rank == Rank::BUBE) return true;
            if (c.suit == Suit::KARO) return true; // all diamonds trump
            return false;
        case GameType::FARBSOLO_KREUZ:
        case GameType::FARBSOLO_PIK:
        case GameType::FARBSOLO_HERZ:
        case GameType::FARBSOLO_KARO:
            return is_farbsolo_trump(c);
        case GameType::DAMENSOLO:
            return is_damen_trump(c);
        case GameType::BUBENSOLO:
            return is_buben_trump(c);
        case GameType::FLEISCHLOSER:
            return false; // no trumps
    }
    return false;
}

int TrumpTable::farbsolo_trump_order(Card c) const {
    // DDV Farbsolo convention within the solo suit: B > D > K > 10 > 9 > A.
    switch (c.rank) {
        case Rank::BUBE: return 0;
        case Rank::DAME: return 1;
        case Rank::KOENIG: return 2;
        case Rank::TEN: return 3;
        case Rank::NINE: return 4;
        case Rank::ASS: return 5;
    }
    return 99;
}

int TrumpTable::trump_order(Card c) const {
    if (!is_trump(c)) return -1;
    switch (type_) {
        case GameType::NORMAL: {
            if (c.suit == Suit::HERZ && c.rank == Rank::TEN) return 0;  // Dulle
            if (c.rank == Rank::DAME) {
                switch (c.suit) {
                    case Suit::KREUZ: return 1;
                    case Suit::PIK: return 2;
                    case Suit::HERZ: return 3;
                    case Suit::KARO: return 4;
                }
            }
            if (c.rank == Rank::BUBE) {
                switch (c.suit) {
                    case Suit::KREUZ: return 5;
                    case Suit::PIK: return 6;
                    case Suit::HERZ: return 7;
                    case Suit::KARO: return 8;
                }
            }
            if (c.suit == Suit::KARO) {
                switch (c.rank) {
                    case Rank::ASS: return 9;
                    case Rank::TEN: return 10;
                    case Rank::KOENIG: return 11;
                    case Rank::NINE: return 12;
                }
            }
            return 99;
        }
        case GameType::FARBSOLO_KREUZ:
        case GameType::FARBSOLO_PIK:
        case GameType::FARBSOLO_HERZ:
        case GameType::FARBSOLO_KARO:
            return farbsolo_trump_order(c);
        case GameType::DAMENSOLO: {
            if (c.rank != Rank::DAME) return -1;
            switch (c.suit) {
                case Suit::KREUZ: return 0;
                case Suit::PIK: return 1;
                case Suit::HERZ: return 2;
                case Suit::KARO: return 3;
            }
            return 99;
        }
        case GameType::BUBENSOLO: {
            if (c.rank != Rank::BUBE) return -1;
            switch (c.suit) {
                case Suit::KREUZ: return 0;
                case Suit::PIK: return 1;
                case Suit::HERZ: return 2;
                case Suit::KARO: return 3;
            }
            return 99;
        }
        case GameType::FLEISCHLOSER:
            return -1;
    }
    return -1;
}

int TrumpTable::suit_rank(Card c) const {
    // Non-trump rank within a suit: 0 = highest (A), then 10, K, 9.
    // B/D used as non-trump (farbsolo off-suit) rank lowest.
    switch (c.rank) {
        case Rank::ASS: return 0;
        case Rank::TEN: return 1;
        case Rank::KOENIG: return 2;
        case Rank::NINE: return 3;
        case Rank::BUBE: return 4;
        case Rank::DAME: return 5;
    }
    return 99;
}

int TrumpTable::num_trump_types() const {
    switch (type_) {
        case GameType::NORMAL: return 13;
        case GameType::FARBSOLO_KREUZ:
        case GameType::FARBSOLO_PIK:
        case GameType::FARBSOLO_HERZ:
        case GameType::FARBSOLO_KARO:
            return 6;
        case GameType::DAMENSOLO: return 4;
        case GameType::BUBENSOLO: return 4;
        case GameType::FLEISCHLOSER: return 0;
    }
    return 0;
}
//==============================================================================
// DoppelkopfEngine
//==============================================================================
DoppelkopfEngine::DoppelkopfEngine(const Config &cfg) : cfg_(cfg), engine_(GameType::NORMAL) {}

void DoppelkopfEngine::set_game_type(GameType t) {
    game_type_ = t;
    engine_ = TrumpTable(t);
}

void DoppelkopfEngine::set_announcement(int team, Announcement a) {
    if (team < 0 || team > 1) return;
    announcements_[team] = a;
}

void DoppelkopfEngine::set_zweite_dulle_sticht(bool v) { zweite_dulle_sticht_ = v; }
void DoppelkopfEngine::set_karlchen_fangen(bool v) { karlchen_fangen_ = v; }

bool DoppelkopfEngine::beats(Card challenger, Card current,
                             bool led_is_trump) const {
    const TrumpTable &tt = engine_;
    bool c_trump = tt.is_trump(challenger);
    bool cur_trump = tt.is_trump(current);

    // Exact duplicate card: first played wins (unless zweite Dulle rule).
    if (challenger == current) {
        if (zweite_dulle_sticht_ &&
            challenger.suit == Suit::HERZ && challenger.rank == Rank::TEN)
            return true; // second Dulle beats first
        return false;
    }

    if (c_trump && cur_trump) {
        return tt.trump_order(challenger) < tt.trump_order(current);
    }
    if (c_trump && !cur_trump) return true;   // trump beats non-trump
    if (!c_trump && cur_trump) return false;  // non-trump loses to trump

    // Both non-trump: only the led suit can win, higher rank wins.
    if (!led_is_trump) {
        if (challenger.suit != current.suit) return false;
        return tt.suit_rank(challenger) < tt.suit_rank(current);
    }
    // Led card was a trump; two non-trumps cannot beat it.
    return false;
}

int DoppelkopfEngine::trick_winner_index(const std::vector<TrickPlay> &trick) const {
    if (trick.empty()) return -1;
    bool led_is_trump = engine_.is_trump(trick[0].card);
    int best = 0;
    for (std::size_t i = 1; i < trick.size(); ++i) {
        if (beats(trick[i].card, trick[best].card, led_is_trump)) best = (int)i;
    }
    return best;
}

TrickResult DoppelkopfEngine::evaluate_trick(const std::vector<TrickPlay> &trick) {
    TrickResult res;
    if (trick.empty()) return res;
    res.winning_card_idx = trick_winner_index(trick);
    res.winner = trick[res.winning_card_idx].player;
    int sum = 0;
    for (const auto &tp : trick) sum += doko::card_points(tp.card);
    res.points = sum;
    for (const auto &tp : trick) {
        if (tp.card.suit == Suit::HERZ && tp.card.rank == Rank::TEN)
            res.contains_dulle = true;
        if (tp.card.suit == Suit::KARO && tp.card.rank == Rank::ASS)
            res.contains_fuchs = true;
    }
    return res;
}

int DoppelkopfEngine::card_points(Card c) { return doko::card_points(c); }

int DoppelkopfEngine::trick_points(const std::vector<Card> &cards) {
    int sum = 0;
    for (const auto &c : cards) sum += doko::card_points(c);
    return sum;
}

void DoppelkopfEngine::add_team_points(int team, int pts) {
    if (team < 0 || team > 1) return;
    team_points_[team] += pts;
}

bool DoppelkopfEngine::doppelkopf_bonus(int team_points) const {
    return team_points >= 40; // Doppelkopf >= 40 Augen
}

bool DoppelkopfEngine::fuchs_gefangen(const std::vector<TrickResult> &tricks,
                                      int team) const {
    // Fuchs = Karo Ass. "Gefangen" if the opposing team took a trick containing it.
    for (const auto &t : tricks) {
        if (t.contains_fuchs && t.winner != -1) {
            // team of winner determined externally; here just report presence.
            return true;
        }
    }
    return false;
}

bool DoppelkopfEngine::karlchen(const std::vector<TrickResult> &tricks,
                                int team) const {
    if (!karlchen_fangen_) return false;
    // Karlchen = Herz 10 taken in the last trick (or caught). Simplified:
    for (const auto &t : tricks) {
        if (t.contains_dulle) return true;
    }
    return false;
}

bool DoppelkopfEngine::has_hochzeit(const std::vector<Card> &hand) const {
    int count = 0;
    for (const auto &c : hand)
        if (c.suit == Suit::KREUZ && c.rank == Rank::DAME) ++count;
    return count >= 2; // both Club-Dames
}

std::vector<Card> DoppelkopfEngine::legal_plays(const std::vector<Card> &hand,
                                                const Card &led_card,
                                                bool trump_broken) const {
    const TrumpTable &tt = engine_;
    std::vector<Card> result;
    bool led_trump = tt.is_trump(led_card);
    Suit led_suit = led_card.suit;

    // Cards of the led suit (or trumps if led card is a trump) must be played
    // if held (Bedienpflicht).
    auto matches_led = [&](Card c) {
        if (led_trump) return tt.is_trump(c);
        return c.suit == led_suit && !tt.is_trump(c);
    };

    std::vector<Card> following;
    for (const auto &c : hand)
        if (matches_led(c)) following.push_back(c);

    if (!following.empty()) return following;

    // Cannot follow: may play anything. If trumps not yet broken and led is
    // non-trump, playing a trump is allowed (trumping). No restriction here.
    return hand;
}

bool DoppelkopfEngine::is_valid_play(const std::vector<Card> &hand,
                                     const Card &led_card,
                                     bool trump_broken,
                                     Card played) const {
    auto legal = legal_plays(hand, led_card, trump_broken);
    for (const auto &c : legal)
        if (c == played) return true;
    return false;
}

Card HeuristicDokoBot::select_card(const std::vector<Card> &hand,
                                   const std::vector<Card> &legal,
                                   const std::vector<TrickPlay> &current_trick,
                                   const std::vector<Card> &known_played,
                                   GameType game_type) {
    (void)known_played;
    (void)game_type;
    if (legal.empty()) return hand.empty() ? Card{} : hand[0];
    if (current_trick.empty()) {
        // Lead: prefer a low non-trump off-suit card, else a low trump.
        Card best = legal[0];
        int best_rank = 999;
        for (const auto &c : legal) {
            int r = 0;
            // crude: lower points preferred for leading
            r = doko::card_points(c) * 10;
            if (r < best_rank) {
                best_rank = r;
                best = c;
            }
        }
        return best;
    }
    // Follow: try to win cheaply if we can, else dump highest-point loser.
    Card best = legal[0];
    int best_score = 9999;
    for (const auto &c : legal) {
        int score = doko::card_points(c) * 100;
        // Prefer not taking tricks with high points.
        if (score < best_score) {
            best_score = score;
            best = c;
        }
    }
    return best;
}

//------------------------------------------------------------------------------
// FreeDokoNetworkAdapter (stub, Phase 3)
//------------------------------------------------------------------------------
FreeDokoNetworkAdapter::FreeDokoNetworkAdapter(std::string host, int port)
    : host_(std::move(host)), port_(port) {}
FreeDokoNetworkAdapter::~FreeDokoNetworkAdapter() { disconnect(); }

bool FreeDokoNetworkAdapter::connect() {
    // Stub: real implementation would open a TCP socket to FreeDoko's
    // network-player port and speak its line-based protocol.
    connected_ = true;
    std::cout << "[freedoko] stub connect to " << host_ << ":" << port_
              << " (protocol not yet wired)\n";
    return true;
}

void FreeDokoNetworkAdapter::disconnect() { connected_ = false; }

Card FreeDokoNetworkAdapter::select_card(const std::vector<Card> &hand,
                                         const std::vector<Card> &legal,
                                         const std::vector<TrickPlay> &current_trick,
                                         const std::vector<Card> &known_played,
                                         GameType game_type) {
    (void)current_trick;
    (void)known_played;
    (void)game_type;
    if (legal.empty()) return hand.empty() ? Card{} : hand[0];
    if (connected_) {
        // Stub: would send hand/state, receive chosen card code, parse it.
        std::cout << "[freedoko] stub select_card (no protocol response)\n";
    }
    return legal[0];
}

} // namespace doko

