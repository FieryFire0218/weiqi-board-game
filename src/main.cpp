#include <SFML/Graphics.hpp>
#include <SFML/Network.hpp>
#include <vector>
#include "board.hpp"
#include "stone.hpp"
#include <string>
#include <iostream>
#include <sstream>
#include <deque>
#include <future>
#include <chrono>
#include <iomanip>
#include <cmath>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <algorithm>
using namespace std;
using namespace sf;

static const unsigned short kPort = 53000;

static deque<string> pendingStates;

struct RematchState {
    unsigned long long gameNumber = 1;
    bool localReady = false;
    bool remoteReady = false;
};

static bool isFinished(
    bool gameEnded,
    const ScoreReview& review,
    const ResignationState& resignation
) {
    return resignation.finished ||
        (gameEnded && review.finalized);
}

static void startRematch(
    vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    RuleHistory& history,
    ScoreReview& review,
    ResignationState& resignation,
    RematchState& rematch
) {
    stones.clear();
    isBlackTurn = true;
    consecutivePasses = 0;
    gameEnded = false;

    history = RuleHistory{};
    review = ScoreReview{};
    resignation = ResignationState{};

    ++rematch.gameNumber;
    rematch.localReady = false;
    rematch.remoteReady = false;
}

static bool applyRematchMessage(
    const string& line,
    vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    RuleHistory& history,
    ScoreReview& review,
    ResignationState& resignation,
    RematchState& rematch,
    bool isHost
) {
    istringstream input(line);
    string tag;
    string extra;
    unsigned long long gameNumber = 0;

    if (!(input >> tag >> gameNumber) || (input >> extra)) {
        return false;
    }

    if (!isFinished(gameEnded, review, resignation)) {
        return false;
    }

    if (tag == "REMATCH_READY") {
        if (gameNumber != rematch.gameNumber) {
            return false;
        }

        rematch.remoteReady = true;
        return true;
    }

    if (tag == "REMATCH_START") {
        // Only the host starts a mutually accepted rematch.
        if (isHost ||
            gameNumber != rematch.gameNumber + 1 ||
            !rematch.localReady ||
            !rematch.remoteReady) {
            return false;
        }

        startRematch(
            stones,
            isBlackTurn,
            consecutivePasses,
            gameEnded,
            history,
            review,
            resignation,
            rematch
        );

        return true;
    }

    return false;
}

static void enqueueState(
    const vector<Stone>& stones,
    bool isBlackTurn,
    int consecutivePasses,
    bool gameEnded,
    unsigned long long revision
) {
    pendingStates.push_back(
        "STATE " +
        to_string(revision) + " " +
        serializeBoard(stones) + " " +
        (isBlackTurn ? "1" : "0") + " " +
        to_string(consecutivePasses) + " " +
        (gameEnded ? "1" : "0") + "\n"
    );
}

static Socket::Status pumpSend(TcpSocket& socket) {
    // Bound network work so it cannot monopolize a frame.
    for (int attempt = 0;
         attempt < 8 && !pendingStates.empty();
         ++attempt) {
        string& message = pendingStates.front();
        size_t sent = 0;

        const Socket::Status status =
            socket.send(message.data(), message.size(), sent);

        if (status == Socket::Done || status == Socket::Partial) {
            message.erase(0, sent);

            if (message.empty()) {
                pendingStates.pop_front();
            }

            if (sent == 0) {
                break;
            }
        } else if (status == Socket::NotReady) {
            break;
        } else {
            return status;
        }
    }

    return Socket::Done;
}

static bool applyRemoteState(
    const string& line,
    vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    RuleHistory& history,
    unsigned long long& revision,
    bool myColorIsBlack
) {
    string tag;
    string boardKey;
    string extra;
    unsigned long long incomingRevision = 0;
    int turnBit = -1;
    int incomingPasses = -1;
    int endedBit = -1;

    istringstream input(line);

    if (!(input >> tag
                >> incomingRevision
                >> boardKey
                >> turnBit
                >> incomingPasses
                >> endedBit)) {
        return false;
    }

    if (input >> extra) {
        return false;
    }

    if (tag != "STATE" ||
        incomingRevision != revision + 1 ||
        boardKey.size() !=
            static_cast<size_t>(boardSize * boardSize) ||
        (turnBit != 0 && turnBit != 1) ||
        incomingPasses < 0 ||
        incomingPasses > 2 ||
        (endedBit != 0 && endedBit != 1)) {
        return false;
    }

    for (char cell : boardKey) {
        if (cell != '0' && cell != 'B' && cell != 'W') {
            return false;
        }
    }

    // The remote player may only act on their own turn.
    if (isBlackTurn == myColorIsBlack || gameEnded) {
        return false;
    }

    const string before = serializeBoard(stones);

    vector<Stone> candidateStones = stones;
    bool candidateTurn = isBlackTurn;
    int candidatePasses = consecutivePasses;
    bool candidateEnded = gameEnded;
    RuleHistory candidateHistory = history;

    bool accepted = false;

    if (boardKey == before) {
        // A legal pass leaves the board unchanged.
        accepted = tryPass(
            candidateStones,
            candidateTurn,
            candidatePasses,
            candidateEnded,
            candidateHistory
        );
    } else {
        // Identify the single newly placed stone.
        const char movingColor = isBlackTurn ? 'B' : 'W';
        int placedIndex = -1;

        for (size_t i = 0; i < boardKey.size(); ++i) {
            if (before[i] == '0' && boardKey[i] == movingColor) {
                if (placedIndex != -1) {
                    return false;
                }

                placedIndex = static_cast<int>(i);
            }
        }

        if (placedIndex == -1) {
            return false;
        }

        accepted = tryPlaceStone(
            candidateStones,
            candidateTurn,
            candidatePasses,
            candidateEnded,
            candidateHistory,
            placedIndex % boardSize,
            placedIndex / boardSize
        );
    }

    // The received snapshot must exactly match the result of a legal action.
    if (!accepted ||
        serializeBoard(candidateStones) != boardKey ||
        candidateTurn != (turnBit == 1) ||
        candidatePasses != incomingPasses ||
        candidateEnded != (endedBit == 1)) {
        return false;
    }

    stones.swap(candidateStones);
    isBlackTurn = candidateTurn;
    consecutivePasses = candidatePasses;
    gameEnded = candidateEnded;
    history = candidateHistory;
    revision = incomingRevision;

    return true;
}

static bool applyRemoteReviewMessage(
    const string& line,
    const vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    ScoreReview& review,
    unsigned long long& revision,
    bool myColorIsBlack
) {
    if (!gameEnded ||
        !review.active ||
        review.finalized ||
        isBlackTurn == myColorIsBlack) {
        return false;
    }

    istringstream input(line);

    string tag;
    string key;
    string extra;
    unsigned long long incomingRevision;
    int turnBit = -1;
    int approvals = -1;

    if (!(input >> tag >> incomingRevision) ||
        incomingRevision != revision + 1) {
        return false;
    }

    if (tag == "REVIEW") {
        if (!(input >> key >> turnBit >> approvals) ||
            key.size() !=
                static_cast<size_t>(boardSize * boardSize) ||
            approvals < 0 ||
            approvals > 2) {
            return false;
        }

        if (key.find_first_not_of("01") != string::npos) {
            return false;
        }
    } else if (tag == "RESUME") {
        if (!(input >> turnBit)) {
            return false;
        }
    } else {
        return false;
    }

    if ((turnBit != 0 && turnBit != 1) || (input >> extra)) {
        return false;
    }

    ScoreReview nextReview = review;
    bool nextTurn = isBlackTurn;
    int nextPasses = consecutivePasses;
    bool nextEnded = gameEnded;

    char action = tag == "RESUME" ? 'R' : 'A';
    int x = -1;
    int y = -1;

    if (tag == "REVIEW" && key != review.dead) {
        size_t position = 0;

        while (key[position] == review.dead[position]) {
            ++position;
        }

        action = 'T';
        x = static_cast<int>(position) % boardSize;
        y = static_cast<int>(position) / boardSize;
    }

    if (!applyReviewAction(
            stones,
            nextTurn,
            nextPasses,
            nextEnded,
            nextReview,
            action,
            x,
            y) ||
        nextTurn != (turnBit == 1)) {
        return false;
    }

    // Reject arbitrary masks, partial groups, and fabricated approvals.
    if (tag == "REVIEW" &&
        (nextReview.dead != key ||
         nextReview.approvals != approvals)) {
        return false;
    }

    review = nextReview;
    isBlackTurn = nextTurn;
    consecutivePasses = nextPasses;
    gameEnded = nextEnded;
    revision = incomingRevision;

    return true;
}

static bool applyResignationMessage(
    const string& line,
    ResignationState& resignation,
    const ScoreReview& review,
    bool myColorIsBlack
) {
    if (line == "RESIGN_REQUEST") {
        if (!myColorIsBlack) {
            return false;
        }

        // A completed scoring result cannot be replaced by a late request.
        if (review.finalized && !resignation.finished) {
            pendingStates.push_back("RESIGN_REJECT\n");
            return true;
        }

        if (!resignation.finished) {
            finishResignation(resignation, false);
        }

        // If the host already resigned, preserve that existing decision.
        pendingStates.push_back(
            string("RESIGN_RESULT ") +
            (resignation.blackResigned ? "B" : "W") +
            "\n"
        );

        return true;
    }

    if (line == "RESIGN_REJECT") {
        if (myColorIsBlack ||
            !resignation.pending ||
            resignation.finished) {
            return false;
        }

        resignation.confirmationOpen = false;
        resignation.pending = false;
        resignation.requestSent = false;

        return true;
    }

    istringstream input(line);

    string tag;
    string color;
    string extra;

    if (!(input >> tag >> color) ||
        tag != "RESIGN_RESULT" ||
        (color != "B" && color != "W") ||
        (input >> extra) ||
        myColorIsBlack) {
        return false;
    }

    // Only the host may send a resignation result.
    const bool blackResigned = color == "B";

    if (resignation.finished &&
        resignation.blackResigned != blackResigned) {
        return false;
    }

    finishResignation(resignation, blackResigned);
    return true;
}

static Socket::Status recvState(
    TcpSocket& socket,
    string& buffer,
    vector<Stone>& stones,
    bool& isBlackTurn,
    int& consecutivePasses,
    bool& gameEnded,
    RuleHistory& history,
    ScoreReview& review,
    ResignationState& resignation,
    RematchState& rematch,
    unsigned long long& revision,
    bool myColorIsBlack,
    bool isHost
) {
    for (int reads = 0; ; ++reads) {
        // Process buffered messages BEFORE attempting another receive.
        size_t newline;

        while ((newline = buffer.find('\n')) != string::npos) {
            const string line = buffer.substr(0, newline);
            buffer.erase(0, newline + 1);

            bool valid = false;

            if (line.rfind("REMATCH_", 0) == 0) {
                valid = applyRematchMessage(
                    line,
                    stones,
                    isBlackTurn,
                    consecutivePasses,
                    gameEnded,
                    history,
                    review,
                    resignation,
                    rematch,
                    isHost
                );
            } else if (line.rfind("RESIGN", 0) == 0) {
                valid = applyResignationMessage(
                    line,
                    resignation,
                    review,
                    myColorIsBlack
                );
            } else if (
                line.rfind("REVIEW ", 0) == 0 ||
                line.rfind("RESUME ", 0) == 0
            ) {
                valid = applyRemoteReviewMessage(
                    line,
                    stones,
                    isBlackTurn,
                    consecutivePasses,
                    gameEnded,
                    review,
                    revision,
                    myColorIsBlack
                );
            } else {
                valid = applyRemoteState(
                    line,
                    stones,
                    isBlackTurn,
                    consecutivePasses,
                    gameEnded,
                    history,
                    revision,
                    myColorIsBlack
                );

                // The received action may have been the second pass.
                if (valid && gameEnded && !review.active) {
                    beginScoreReview(review, isBlackTurn);
                }
            }

            if (!valid) {
                return Socket::Error;
            }
        }

        if (reads >= 8) {
            return Socket::Done;
        }

        char data[2048];
        size_t received = 0;

        const Socket::Status status =
            socket.receive(data, sizeof(data), received);

        if (status == Socket::NotReady) {
            return Socket::Done;
        }

        if (status != Socket::Done) {
            return status;
        }

        buffer.append(data, received);

        // Prevent an invalid peer from growing the buffer indefinitely.
        if (buffer.size() > 16384) {
            return Socket::Error;
        }
    }
}

static bool parseHostAddress(
    const string& text,
    IpAddress& result
) {
    if (text == "localhost") {
        result = IpAddress::LocalHost;
        return true;
    }

    istringstream input(text);
    int octets[4];

    for (int i = 0; i < 4; ++i) {
        if (!(input >> octets[i]) ||
            octets[i] < 0 ||
            octets[i] > 255) {
            return false;
        }

        if (i < 3) {
            char separator;

            if (!(input >> separator) || separator != '.') {
                return false;
            }
        }
    }

    input >> ws;

    if (!input.eof()) {
        return false;
    }

    result = IpAddress(
        static_cast<Uint8>(octets[0]),
        static_cast<Uint8>(octets[1]),
        static_cast<Uint8>(octets[2]),
        static_cast<Uint8>(octets[3])
    );

    return true;
}

static string formatPoints(double value) {
    ostringstream output;
    output << fixed << setprecision(1) << value;
    return output.str();
}

static string buildSgf(const RuleHistory& history, const vector<Stone>& stones,
                       const ScoreReview& review, const ResignationState& resignation) {
    string result;
    if (resignation.finished) {
        result = resignation.blackResigned ? "W+R" : "B+R";
    } else {
        const FinalScore score = calculateFinalScore(stones, review);
        const double margin = score.black - score.white;

        if (margin == 0) {
            result = "0";
        } else {
            result = string(margin > 0 ? "B+" : "W+") +
                     formatPoints(std::abs(margin));
        }
    }

    ostringstream sgf;
    sgf << "(;GM[1]FF[4]CA[UTF-8]SZ[" << boardSize
        << "]KM[" << formatPoints(komi) << "]RE[" << result << "]";

    for (const auto& move : history.moves) {
        sgf << (move.isBlack ? ";B[" : ";W[");
        if (move.kind == MoveKind::Place) {
            sgf << static_cast<char>('a' + move.x)
                << static_cast<char>('a' + move.y);
        }
        sgf << ']';
    }

    if (review.finalized && !resignation.finished) {
        bool first = true;
        for (const auto& stone : stones) {
            if (review.dead[stone.y * boardSize + stone.x] != '1') continue;

            if (first) {
                sgf << ";C[Stones marked dead at scoring.]MA";
                first = false;
            }
            sgf << '[' << static_cast<char>('a' + stone.x)
                << static_cast<char>('a' + stone.y) << ']';
        }
    }

    sgf << ")\n";
    return sgf.str();
}

static string saveSgf(const string& record) {
    error_code error;
    filesystem::create_directories("records", error);
    if (error) return "Cannot create records/: " + error.message();

    for (unsigned int n = 1; ; ++n) {
        const string path = "records/game-" + to_string(n) + ".sgf";
        FILE* file = fopen(path.c_str(), "wx");

        if (!file) {
            if (errno == EEXIST) continue;
            return "Cannot open " + path + ": " + strerror(errno);
        }

        const bool written =
            fwrite(record.data(), 1, record.size(), file) == record.size();
        const bool closed = std::fclose(file) == 0;

        if (written && closed) return "Saved " + path;

        filesystem::remove(path, error);
        return "Write failed for " + path;
    }
}

enum class StartMode { Local, Host, Join, Quit };

static StartMode showStartMenu(RenderWindow& window, const Font& font,
                               IpAddress& hostIp) {
    const FloatRect local(40, 76, 320, 42);
    const FloatRect host(40, 128, 320, 42);
    const FloatRect field(40, 218, 320, 40);
    const FloatRect join(40, 268, 320, 42);

    string address;
    bool invalid = false;
    View menu(FloatRect(0, 0, 400, 400));

    auto fitView = [&] {
        const auto size = window.getSize();
        if (size.x == 0 || size.y == 0) return;

        const float scale = 400.f / min(size.x, size.y);
        menu.setSize(size.x * scale, size.y * scale);
        window.setView(menu);
    };

    auto label = [&](float x, float y, unsigned int size, const string& value) {
        Text text(value, font, size);
        text.setPosition(x, y);
        window.draw(text);
    };

    auto box = [&](const FloatRect& r, const string& value, Color color) {
        RectangleShape shape(Vector2f(r.width, r.height));
        shape.setPosition(r.left, r.top);
        shape.setFillColor(color);
        window.draw(shape);
        label(r.left + 12, r.top + 8, 17, value);
    };

    fitView();
    while (window.isOpen()) {
        window.clear(Color(28, 32, 38));
        label(40, 20, 28, "Go / Weiqi");

        const Color button(65, 78, 93);
        box(local, "Local game", button);
        box(host, "Host game as Black", button);
        label(40, 192, 15, "Join address (type to change)");
        box(field, address.empty() ? "127.0.0.1 (default)" : address + "|",
            Color(48, 55, 65));
        box(join, "Join game as White", button);
        label(40, 326, 14, invalid ? "Use an IPv4 address or localhost."
                                   : "Enter to join. Esc to quit.");
        window.display();

        Event e;
        if (!window.waitEvent(e)) return StartMode::Quit;

        do {
            if (e.type == Event::Closed ||
                (e.type == Event::KeyPressed && e.key.code == Keyboard::Escape)) {
                return StartMode::Quit;
            }

            if (e.type == Event::Resized) fitView();

            if (e.type == Event::TextEntered) {
                const auto c = e.text.unicode;
                if (c == 8 && !address.empty()) {
                    address.pop_back();
                    invalid = false;
                } else if (c >= 32 && c <= 126 && address.size() < 32) {
                    address += static_cast<char>(c);
                    invalid = false;
                }
            }

            bool joinRequested = e.type == Event::KeyPressed &&
                                 e.key.code == Keyboard::Enter;

            if (e.type == Event::MouseButtonReleased &&
                e.mouseButton.button == Mouse::Left) {
                const auto p = window.mapPixelToCoords(
                    {e.mouseButton.x, e.mouseButton.y}, menu);

                if (local.contains(p)) return StartMode::Local;
                if (host.contains(p)) return StartMode::Host;
                joinRequested = join.contains(p);
            }

            if (joinRequested) {
                if (parseHostAddress(address.empty() ? "127.0.0.1" : address,
                                     hostIp)) {
                    return StartMode::Join;
                }
                invalid = true;
            }
        } while (window.pollEvent(e));
    }

    return StartMode::Quit;
}

int main(int argc, char** argv) {
    ContextSettings settings;
    settings.antialiasingLevel = 4;
    RenderWindow window(VideoMode(400, 400), "Go/Weiqi/Baduk", Style::Default, settings);
    window.setPosition(Vector2i(300, 10));
    window.setVerticalSyncEnabled(true);
    window.setKeyRepeatEnabled(false);

    Font uiFont;

    if (!uiFont.loadFromFile("assets/DejaVuSans.ttf")) {
        cerr << "Could not load assets/DejaVuSans.ttf.\n"
            << "Run the game from the project root and "
            << "check that the assets directory exists.\n";

        return 1;
    }

    bool networked = false;
    bool isHost = false;
    bool connected = false;

    TcpListener listener;
    TcpSocket socket;
    string recvBuffer;

    // Declare this AFTER socket so the background task finishes before
    // socket is destroyed when main() exits.
    future<Socket::Status> connectTask;

    IpAddress hostIp;
    int connectAttempts = 0;
    const int maxConnectAttempts = 20;
    Clock retryClock;
    string connectionStatus;

    StartMode mode;

    if (argc == 1) {
        mode = showStartMenu(window, uiFont, hostIp);
        if (mode == StartMode::Quit) return 0;
    } else if (argc == 2 && string(argv[1]) == "--host") {
        mode = StartMode::Host;
    } else if (argc == 3 && string(argv[1]) == "--join") {
        if (!parseHostAddress(argv[2], hostIp)) {
            cerr << "Use an IPv4 address or localhost.\n";
            return 1;
        }
        mode = StartMode::Join;
    } else {
        cerr << "Usage:\n"
             << "  " << argv[0] << "\n"
             << "  " << argv[0] << " --host\n"
             << "  " << argv[0] << " --join <IPv4-or-localhost>\n";
        return 1;
    }

    networked = (mode == StartMode::Host || mode == StartMode::Join);
    isHost = (mode == StartMode::Host);

    if (isHost) {
        listener.setBlocking(false);

        if (listener.listen(kPort) != Socket::Done) {
            cerr << "Failed to listen on port " << kPort
                 << ". Is another host already running?\n";
            return 1;
        }

        connectionStatus = "Waiting for White";
        cout << "Waiting for peer on port " << kPort << "...\n";
    } else if (mode == StartMode::Join) {
        connectionStatus = "Connecting";
    }

    const auto boardLabels = makeBoardLabels(uiFont);
    View view = createBoardView();
    updateViewForWindow(window, view);

    vector<Stone> stonePositions;
    bool isBlackTurn = true;
    int consecutivePasses = 0;
    bool gameEnded = false;
    RuleHistory history;
    optional<Vector2i> hovered;
    MoveFeedback feedback;
    ScoreReview review;
    ResignationState resignation;
    RematchState rematch;
    string sgfNotice;
    Clock sgfNoticeClock;
    unsigned long long revision = 0;
    bool connectionLost = false;
    bool myTurn = !networked;
    const bool myColorIsBlack = !networked || isHost;

    while (window.isOpen()) {
        if (networked && !connected && !connectionLost) {
            if (isHost) {
                const Socket::Status status = listener.accept(socket);

                if (status == Socket::Done) {
                    socket.setBlocking(false);
                    connected = true;
                    connectionStatus = "Connected";

                    listener.close();

                    cout << "Client connected\n";
                } else if (status != Socket::NotReady) {
                    connectionLost = true;
                    connectionStatus = "Accept failed";
                    listener.close();

                    cerr << "Failed to accept a connection.\n";
                }
            } else {
                if (
                    connectTask.valid() &&
                    connectTask.wait_for(chrono::milliseconds(0)) ==
                        future_status::ready
                ) {
                    const Socket::Status status = connectTask.get();

                    if (status == Socket::Done) {
                        // The background task is finished. The main thread
                        // can now safely use this socket.
                        socket.setBlocking(false);
                        connected = true;
                        connectionStatus = "Connected";

                        cout << "Connected to host\n";
                    } else if (connectAttempts >= maxConnectAttempts) {
                        connectionLost = true;
                        connectionStatus = "Connection failed";

                        cerr << "Failed to connect after "
                            << maxConnectAttempts << " attempts.\n";
                    } else {
                        retryClock.restart();
                        connectionStatus = "Retrying connection";
                    }
                }

                const bool retryDue =
                    connectAttempts == 0 ||
                    retryClock.getElapsedTime() >= milliseconds(500);

                if (
                    !connected &&
                    !connectionLost &&
                    !connectTask.valid() &&
                    retryDue
                ) {
                    ++connectAttempts;

                    connectionStatus =
                        "Connecting " +
                        to_string(connectAttempts) + "/" +
                        to_string(maxConnectAttempts);

                    connectTask = async(
                        launch::async,
                        [&socket, hostIp]() -> Socket::Status {
                            // Only this task accesses the socket until
                            // the main thread collects its result.
                            socket.setBlocking(true);

                            const Socket::Status status =
                                socket.connect(hostIp, kPort, seconds(1));

                            if (status != Socket::Done) {
                                socket.disconnect();
                            }

                            return status;
                        }
                    );
                }
            }
        }

        // Update permission before processing this frame's input.
        myTurn =
            !connectionLost &&
            (!networked ||
                (connected && isBlackTurn == myColorIsBlack));
        const size_t prevStones = stonePositions.size();
        const int prevPass = consecutivePasses;
        const bool prevEnded = gameEnded;
        const bool prevTurn = isBlackTurn;
        const ScoreReview prevReview = review;

        const bool canRequestResignation =
            !connectionLost &&
            (!networked || connected) &&
            !resignation.pending &&
            !resignation.finished &&
            !(gameEnded && review.finalized);

        if (isFinished(gameEnded, review, resignation)) {
            hovered.reset();
            feedback.message.clear();
            Event event;

            while (window.pollEvent(event)) {
                if (event.type == Event::KeyPressed &&
                    event.key.code == Keyboard::H) {
                    printMoveHistory(history);
                    continue;
                }
                if (event.type == Event::KeyPressed &&
                    event.key.code == Keyboard::S) {
                    sgfNotice = saveSgf(buildSgf(
                        history, stonePositions, review, resignation
                    ));
                    sgfNoticeClock.restart();
                    cout << sgfNotice << '\n';
                    continue;
                }
                if (event.type == Event::Closed) {
                    window.close();
                    continue;
                }

                if (event.type == Event::Resized) {
                    updateViewForWindow(window, view);
                    continue;
                }

                const bool rematchKey =
                    event.type == Event::KeyPressed &&
                    event.key.code == Keyboard::N;

                const bool rematchClick =
                    event.type == Event::MouseButtonPressed &&
                    event.mouseButton.button == Mouse::Left &&
                    getPassButtonBounds(window).contains(
                        static_cast<float>(event.mouseButton.x),
                        static_cast<float>(event.mouseButton.y)
                    );

                const bool canRequestRematch =
                    !connectionLost &&
                    (!networked || connected) &&
                    !rematch.localReady;

                if (canRequestRematch &&
                    (rematchKey || rematchClick)) {
                    rematch.localReady = true;

                    if (networked) {
                        pendingStates.push_back(
                            "REMATCH_READY " +
                            to_string(rematch.gameNumber) +
                            "\n"
                        );
                    }
                }
            }
        } else {
            handleMouseClick(
                window,
                view,
                hovered,
                feedback,
                stonePositions,
                isBlackTurn,
                consecutivePasses,
                gameEnded,
                history,
                review,
                resignation,
                canRequestResignation,
                myColorIsBlack,
                !connectionLost && (!networked || myTurn),
                networked
            );
        }

        if (!window.isOpen()) {
            break;
        }

        if (gameEnded && !review.active) {
            beginScoreReview(review, isBlackTurn);
        }

        const bool changed =
            prevStones != stonePositions.size() ||
            prevPass != consecutivePasses ||
            prevEnded != gameEnded ||
            prevTurn != isBlackTurn ||
            prevReview.active != review.active ||
            prevReview.finalized != review.finalized ||
            prevReview.approvals != review.approvals ||
            prevReview.dead != review.dead;

        if (changed) {
            ++revision;

            if (networked && connected && !connectionLost) {
                if (prevEnded && gameEnded) {
                    // Mark/unmark a group or accept the current score.
                    pendingStates.push_back(
                        "REVIEW " +
                        to_string(revision) + " " +
                        review.dead + " " +
                        (isBlackTurn ? "1" : "0") + " " +
                        to_string(review.approvals) + "\n"
                    );
                } else if (prevEnded && !gameEnded) {
                    // Resume from score review.
                    pendingStates.push_back(
                        "RESUME " +
                        to_string(revision) + " " +
                        (isBlackTurn ? "1" : "0") + "\n"
                    );
                } else {
                    // Ordinary placement or pass.
                    enqueueState(
                        stonePositions,
                        isBlackTurn,
                        consecutivePasses,
                        gameEnded,
                        revision
                    );
                }
            }
        }

        if (resignation.pending && !resignation.requestSent) {
            resignation.requestSent = true;

            if (!networked || isHost) {
                const bool blackResigned = resignation.blackResigned;

                finishResignation(resignation, blackResigned);

                if (networked) {
                    pendingStates.push_back(
                        string("RESIGN_RESULT ") +
                        (blackResigned ? "B" : "W") +
                        "\n"
                    );
                }
            } else {
                pendingStates.push_back("RESIGN_REQUEST\n");
            }
        }

        if (networked && connected && !connectionLost) {
            const Socket::Status sendStatus = pumpSend(socket);

            Socket::Status receiveStatus = Socket::Done;

            if (sendStatus == Socket::Done) {
                receiveStatus = recvState(
                    socket,
                    recvBuffer,
                    stonePositions,
                    isBlackTurn,
                    consecutivePasses,
                    gameEnded,
                    history,
                    review,
                    resignation,
                    rematch,
                    revision,
                    myColorIsBlack,
                    isHost
                );
            }

            if (sendStatus != Socket::Done ||
                receiveStatus != Socket::Done) {
                connectionLost = true;
                connected = false;
                connectionStatus = "Disconnected";
                pendingStates.clear();
                socket.disconnect();

                cerr << "Connection ended or an invalid move was received. "
                    << "Restart both games to reconnect.\n";
            }
        }

        myTurn =
            !connectionLost &&
            (!networked ||
                (connected && isBlackTurn == myColorIsBlack));
        
        const bool canStartRematch =
            isFinished(gameEnded, review, resignation) &&
            rematch.localReady &&
            !connectionLost &&
            (!networked ||
                (connected && isHost && rematch.remoteReady));

        if (canStartRematch) {
            if (networked) {
                pendingStates.push_back(
                    "REMATCH_START " +
                    to_string(rematch.gameNumber + 1) +
                    "\n"
                );
            }

            startRematch(
                stonePositions,
                isBlackTurn,
                consecutivePasses,
                gameEnded,
                history,
                review,
                resignation,
                rematch
            );

            myTurn =
                !networked ||
                (connected && isBlackTurn == myColorIsBlack);
        }

        window.clear(Color(28, 32, 38));
        window.setView(view);
        drawBoard(window);
        for (const auto& label : boardLabels) {
            window.draw(label);
        }
        for (const auto &stone : stonePositions) {
            placeStone(window, stone.x, stone.y, stone.isBlack);
        }
        if (hovered && myTurn && !gameEnded &&
            !resignation.confirmationOpen &&
            !resignation.pending && !resignation.finished) {
            drawHoverStone(window, stonePositions, *hovered, isBlackTurn);
        }
        drawLastMoveMarker(window, history);
        drawDeadMarkers(window, stonePositions, review);

        string playerLine;

        if (networked) {
            playerLine =
                myColorIsBlack ? "You: Black" : "You: White";
        } else {
            playerLine = "Local game";
        }

        if (resignation.finished || (gameEnded && review.finalized)) {
            playerLine += " | Finished";
        } else if (gameEnded) {
            playerLine += " | Review: ";
            playerLine += isBlackTurn ? "Black" : "White";
        } else {
            playerLine += " | Turn: ";
            playerLine += isBlackTurn ? "Black" : "White";
        }

        playerLine += " | Moves " + to_string(history.moves.size()) + " (H)";
        string statusLine;
        string detailLine;

        if (resignation.finished) {
            statusLine = resignation.blackResigned
                ? "White wins by resignation"
                : "Black wins by resignation";

            detailLine = resignation.blackResigned
                ? "Black conceded the game."
                : "White conceded the game.";
        } else if (connectionLost) {
            statusLine = connectionStatus;
            detailLine = "Restart both games to reconnect.";
        } else if (networked && !connected) {
            statusLine = connectionStatus;

            detailLine = isHost
                ? "Black moves first once White connects."
                : "Waiting to connect to the host.";
        } else if (resignation.confirmationOpen) {
            statusLine = resignation.blackResigned
                ? "Resign as Black?"
                : "Resign as White?";

            detailLine = "Y: confirm resignation | Esc: cancel";
        } else if (resignation.pending) {
            statusLine = "Waiting for host confirmation";
            detailLine = "Resignation requested.";
        } else if (gameEnded) {
            const FinalScore score =
                calculateFinalScore(stonePositions, review);

            statusLine =
                "B: " + formatPoints(score.black) +
                " | W: " + formatPoints(score.white);

            if (review.finalized) {
                const double margin =
                    std::abs(score.black - score.white);

                if (score.black > score.white) {
                    detailLine =
                        "Black wins by " + formatPoints(margin);
                } else if (score.white > score.black) {
                    detailLine =
                        "White wins by " + formatPoints(margin);
                } else {
                    detailLine = "Draw";
                }

                detailLine += " | White komi: 7.5";
            } else {
                statusLine +=
                    " | Accepted: " +
                    to_string(review.approvals) + "/2";

                if (myTurn) {
                    detailLine =
                        "Click group: dead/alive | Accept/P | R: resume";
                } else {
                    detailLine =
                        "Waiting for review | Red dots: marked dead";
                }
            }
        } else {
            statusLine = !networked
                ? "Place a stone or pass."
                : (myTurn
                    ? "Your move"
                    : (isBlackTurn
                        ? "Waiting for Black"
                        : "Waiting for White"));

            detailLine =
                "Click: place | P / button: pass | Passes: " +
                to_string(consecutivePasses);
        }

        const bool finished =
            isFinished(gameEnded, review, resignation);

        if (finished) {
            if (connectionLost) {
                detailLine = "Disconnected. Restart to reconnect.";
            } else if (networked && !connected) {
                detailLine = "Waiting for connection.";
            } else if (!networked) {
                detailLine = "Again / N: new game";
            } else if (rematch.localReady) {
                detailLine = rematch.remoteReady
                    ? "Starting rematch..."
                    : "Rematch requested. Waiting for opponent.";
            } else if (rematch.remoteReady) {
                detailLine = "Rematch offered. Again / N: accept";
            } else {
                detailLine = "Again / N: request rematch";
            }
        }

        if (!finished) {
            sgfNotice.clear();
        } else if (!sgfNotice.empty() &&
                   sgfNoticeClock.getElapsedTime().asSeconds() < 3.f) {
            detailLine = sgfNotice;
        } else {
            detailLine += " | S: export";
        }

        const bool canRematch =
            finished &&
            !connectionLost &&
            (!networked || connected) &&
            !rematch.localReady;

        const bool canAct =
            !connectionLost &&
            !resignation.confirmationOpen &&
            !resignation.pending &&
            !resignation.finished &&
            (!networked || (connected && myTurn)) &&
            (!gameEnded || (review.active && !review.finalized));

        const bool canResignNow =
            !connectionLost &&
            !resignation.confirmationOpen &&
            !resignation.pending &&
            !resignation.finished &&
            (!networked || connected) &&
            !(gameEnded && review.finalized);

        const string buttonLabel =
            finished
                ? (rematch.localReady ? "Wait" : "Again")
                : (gameEnded ? "Accept" : "Pass");

        if (canAct && !gameEnded && !feedback.message.empty() &&
            feedback.timer.getElapsedTime().asSeconds() < 2.5f) {
            detailLine = feedback.message;
        }

        drawStatusPanel(
            window,
            uiFont,
            playerLine,
            statusLine,
            detailLine,
            canAct || canRematch,
            buttonLabel,
            canResignNow
        );

        window.display();
    }
    return 0;
}