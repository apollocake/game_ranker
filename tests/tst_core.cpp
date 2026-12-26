#include "core/AccountStore.h"
#include "core/BoardStore.h"
#include "core/Database.h"
#include "core/GogClient.h"
#include "core/GameDetails.h"
#include "core/Reviews.h"
#include "core/SaveFile.h"
#include "core/SteamClient.h"
#include "core/SteamStore.h"
#include "core/TitleSearch.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <QUrlQuery>

namespace {

QSqlDatabase memoryDb()
{
    static int n = 0;
    auto db = Database::open(QStringLiteral(":memory:"), {}, QStringLiteral("test-%1").arg(++n));
    if (!db)
        qFatal("%s", qPrintable(db.error()));
    return *db;
}

StoreGame steam(const QString &appId, const QString &title)
{
    return {QStringLiteral("steam"), appId, title, QStringLiteral("cover-") + appId, QStringLiteral("page-") + appId};
}

QDateTime t0()
{
    return QDateTime(QDate(2026, 11, 30), QTime(12, 0), QTimeZone::UTC);
}

} // namespace

// ---------------------------------------------------------------------------

class BoardStoreTest : public QObject
{
    Q_OBJECT

    /// "S: A B | A: C | tray: D", by title, leaving out empty tiers.
    static QString show(const BoardStore &store)
    {
        QStringList parts;
        for (const auto &list : store.board()) {
            QStringList titles;
            for (const auto &item : list.items) {
                QStringList group;
                for (const auto &g : item.group)
                    group << g.title;
                titles << (item.isGroup() ? item.title + "[" + group.join(u' ') + "]" : item.title);
            }
            if (!titles.isEmpty() || list.name == Lists::Tray)
                parts << list.name + ": " + titles.join(u' ');
        }
        return parts.join(" | ");
    }
    static QString id(char title) { return QStringLiteral("steam:%1").arg(int(title)); }
    static QList<StoreGame> owned(const QStringList &titles)
    {
        QList<StoreGame> l;
        for (const auto &t : titles)
            l << steam(QString::number(t[0].unicode()), t);
        return l;
    }

private slots:
    void boardIsAlwaysAListOfAllLists()
    {
        QStringList names;
        for (const auto &list : BoardStore(memoryDb()).board())
            names << list.name;
        QCOMPARE(names, QStringList({"S", "A", "B", "C", "D", "tray"}));
    }

    void moving()
    {
        BoardStore store(memoryDb());
        QCOMPARE(*store.upsertFromStore("steam", owned({"D", "B", "A", "C"})), (UpsertResult{4, 0, 0}));
        QCOMPARE(show(store), "tray: A B C D"); // new games by title
        QVERIFY(store.move(id('A'), "S"));
        QVERIFY(store.move(id('B'), "S"));          // at the end
        QVERIFY(store.move(id('C'), "S", id('B'))); // in between
        QCOMPARE(show(store), "S: A C B | tray: D");
        QVERIFY(store.move(id('B'), "S", id('A')));
        QCOMPARE(show(store), "S: B A C | tray: D");
        QVERIFY(store.move(id('B'), "S", id('C'))); // down within the list
        QCOMPARE(show(store), "S: A B C | tray: D");
        QVERIFY(store.move(id('A'), "D"));
        QVERIFY(store.move(id('B'), Lists::Tray, id('D'))); // the tray is an ordered list too
        QVERIFY(store.move(id('C'), Lists::Tray));
        QCOMPARE(show(store), "D: A | tray: B D C");
        QVERIFY(store.move(id('B'), Lists::Tray, id('B'))); // onto itself
        QCOMPARE(show(store), "D: A | tray: B D C");
    }

    void movingSeveral()
    {
        BoardStore store(memoryDb());
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C", "D", "E", "F", "G"})));
        for (const char c : {'A', 'B', 'C'})
            QVERIFY(store.move(id(c), "A"));
        for (const char c : {'D', 'E'})
            QVERIFY(store.move(id(c), "C"));
        QCOMPARE(show(store), "A: A B C | C: D E | tray: F G");
        // From several lists, picked in any order: they keep the board's order.
        QVERIFY(store.move(QStringList{id('G'), id('D'), id('A')}, "B"));
        QCOMPARE(show(store), "A: B C | B: A D G | C: E | tray: F");
        QVERIFY(store.move(QStringList{id('E'), id('C')}, "B", id('D'))); // in between
        QCOMPARE(show(store), "A: B | B: A C E D G | tray: F");
        QVERIFY(store.move(QStringList{id('A'), id('E'), id('G')}, "B", id('E'))); // before one of themselves
        QCOMPARE(show(store), "A: B | B: C A E G D | tray: F");
        QVERIFY(store.move(QStringList{id('D'), id('C')}, "B", id('D'))); // ...with nothing after it
        QCOMPARE(show(store), "A: B | B: A E G C D | tray: F");
        QVERIFY(!store.move(QStringList{id('A'), "steam:404"}, "S")); // all or nothing
        QCOMPARE(show(store), "A: B | B: A E G C D | tray: F");
    }

    void grouping()
    {
        BoardStore store(memoryDb());
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C", "D", "E", "F", "G"})));
        QVERIFY(store.move(QStringList{id('A'), id('B'), id('C')}, "A"));
        QVERIFY(store.move(QStringList{id('D'), id('E')}, "C"));
        QCOMPARE(show(store), "A: A B C | C: D E | tray: F G");

        // Across tiers, in place of the one that was right-clicked (E), with another main game (B).
        QVERIFY(store.setGroup(id('E'), {id('B'), id('A'), id('E')}, "Mix"));
        QCOMPARE(show(store), "A: C | C: D Mix[B A E] | tray: F G");
        QCOMPARE(store.item(id('B'))->imageUrl, "cover-66");
        QVERIFY(!store.item(id('A'))); // has no cover of its own now

        // Moving it is like moving a game, also together with one.
        QVERIFY(store.move(QStringList{id('B'), id('C')}, "S"));
        QCOMPARE(show(store), "S: C Mix[B A E] | C: D | tray: F G");

        // Editing: another main game, another title, A left out.
        QVERIFY(store.setGroup(id('B'), {id('E'), id('B')}, "Duo"));
        QCOMPARE(show(store), "S: C Duo[E B] A | C: D | tray: F G");
        // Adding to a group, in place of a single game.
        QVERIFY(store.setGroup(id('D'), {id('E'), id('B'), id('D')}, "Trio"));
        QCOMPARE(show(store), "S: C A | C: Trio[E B D] | tray: F G");
        // Breaking it up.
        QVERIFY(store.setGroup(id('E'), {}, {}));
        QCOMPARE(show(store), "S: C A | C: E B D | tray: F G");
    }

    void groupLimits()
    {
        BoardStore store(memoryDb());
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C"})));
        QVERIFY(store.move(QStringList{id('A'), id('B')}, "S"));
        QVERIFY(!store.setGroup(id('A'), {id('A'), id('C')}, "X")); // C isn't ranked
        QVERIFY(!store.setGroup(id('C'), {id('A'), id('B')}, "X"));
        QVERIFY(!store.setGroup(id('A'), {id('A')}, "X"));
        QCOMPARE(show(store), "S: A B | tray: C");

        QVERIFY(store.setGroup(id('A'), {id('A'), id('B')}, "X"));
        QVERIFY(store.move(id('A'), Lists::Tray, id('C'))); // the tray has no groups
        QCOMPARE(show(store), "tray: A B C");
        QVERIFY(store.move(QStringList{id('A'), id('B')}, "S"));
        QVERIFY(store.setGroup(id('A'), {id('B'), id('A')}, "X"));
        QVERIFY(store.setTiers({{"D", {id('A')}}})); // ranking and resetting break them up
        QCOMPARE(show(store), "D: A | tray: B C");
    }

    void groupsAndTheLibrary()
    {
        BoardStore store(memoryDb());
        auto games = owned({"A", "B", "C"});
        QVERIFY(store.upsertFromStore("steam", games));
        QVERIFY(store.move(QStringList{id('A'), id('B'), id('C')}, "S"));
        QVERIFY(store.setGroup(id('A'), {id('A'), id('B')}, "X"));
        QVERIFY(!store.item(id('A'))->played);
        games[1].played = true;
        QVERIFY(store.upsertFromStore("steam", games));
        QVERIFY(store.item(id('A'))->played); // any of them will do
        QVERIFY(store.upsertFromStore("steam", owned({"B", "C"})));
        QCOMPARE(show(store), "S: X[A B] C | tray: "); // still there without its main game
        QVERIFY(store.upsertFromStore("steam", owned({"C"})));
        QCOMPARE(show(store), "S: C | tray: ");
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C"})));
        QCOMPARE(show(store), "S: X[A B] C | tray: ");
    }

    void savingAndLoading()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("a.gameranker");
        auto db = memoryDb();
        BoardStore store(db);
        StoreAccount account;
        account.store = "gog";
        account.refreshToken = "SECRET-TOKEN";
        QVERIFY(AccountStore(db).saveAccount(account));
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C", "D", "E", "F", "G"})));
        QVERIFY(store.move(QStringList{id('A'), id('B'), id('C')}, "S"));
        QVERIFY(store.setGroup(id('B'), {id('C'), id('B')}, "Duo"));
        QVERIFY(store.move(id('D'), "D"));
        QVERIFY(store.move(id('G'), Lists::Tray, id('E')));
        QVERIFY(store.setPlayed(id('A'), true));
        const QString saved = "S: A Duo[C B] | D: D | tray: G E F";
        QCOMPARE(show(store), saved);
        QVERIFY(SaveFile::write(path, store.snapshot()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto text = file.readAll();
        QVERIFY(!text.contains("SECRET") && !text.contains("account"));

        // Everything changes: the board, the ticks, the logins and the library.
        QVERIFY(store.setTiers({{"B", {id('F'), id('A')}}}));
        QVERIFY(store.setPlayed(id('A'), false));
        QVERIFY(store.setPlayed(id('E'), true));
        account.refreshToken = "newer";
        QVERIFY(AccountStore(db).saveAccount(account));
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C", "D", "E", "F", "X", "Y"}))); // G is gone, X and Y are new
        QVERIFY(store.move(id('X'), "S"));
        QVERIFY(store.setPlayed(id('X'), true));

        const auto save = SaveFile::read(path);
        QVERIFY2(save, save ? "" : qPrintable(save.error()));
        QCOMPARE(*store.restore(*save), 0);
        QCOMPARE(show(store), "S: A Duo[C B] | D: D | tray: E F X Y");
        QVERIFY(store.game(id('A'))->played);
        QVERIFY(!store.game(id('E'))->played);
        QVERIFY(store.game(id('X'))->played); // the save doesn't know X, so its tick stays
        QCOMPARE(AccountStore(db).account("gog")->refreshToken, "newer");
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C", "D", "E", "F", "G", "X", "Y"})));
        QCOMPARE(show(store), saved + " X Y"); // G's spot was restored as well
    }

    void loadingIntoAnotherLibrary()
    {
        BoardStore from(memoryDb()), to(memoryDb());
        QVERIFY(from.upsertFromStore("steam", owned({"A", "B", "C", "D", "E"})));
        QVERIFY(from.move(QStringList{id('A'), id('B'), id('C'), id('D')}, "A"));
        QVERIFY(from.setGroup(id('A'), {id('A'), id('B'), id('C')}, "Trio"));
        QVERIFY(to.upsertFromStore("steam", owned({"B", "C", "Z"})));
        QCOMPARE(*to.restore(from.snapshot()), 3); // A, D and E
        QCOMPARE(show(to), "A: Trio[B C] | tray: Z"); // the next game stands in for the main one
        BoardStore one(memoryDb());
        QVERIFY(one.upsertFromStore("steam", owned({"C"})));
        QVERIFY(one.restore(from.snapshot()));
        QCOMPARE(show(one), "A: C | tray: "); // one game is no group
    }

    void badSaves_data()
    {
        QTest::addColumn<QByteArray>("text");
        const auto save = [](const QByteArray &lists, const QByteArray &played = "{}", const QByteArray &version = "1") {
            return R"({"format":"game-ranker-save","version":)" + version + R"(,"lists":)" + lists + R"(,"played":)" + played + "}";
        };
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("not json") << QByteArray("hello");
        QTest::newRow("cut off") << save("[]").chopped(5);
        QTest::newRow("other json") << QByteArray(R"({"lists":[],"played":{}})");
        QTest::newRow("newer") << save("[]", "{}", "2");
        QTest::newRow("no lists") << save("7");
        QTest::newRow("bad list") << save(R"([{"name":"S"}])");
        QTest::newRow("bad item") << save(R"([{"name":"S","items":[5]}])");
        QTest::newRow("bad group") << save(R"([{"name":"S","items":[{"title":"x","games":[1]}]}])");
        QTest::newRow("bad played") << save("[]", R"({"a":"yes"})");
    }
    void badSaves()
    {
        QFETCH(QByteArray, text);
        QTemporaryDir dir;
        QFile file(dir.filePath("bad.gameranker"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
        file.close();
        QVERIFY(!SaveFile::read(file.fileName()));
        QVERIFY(!SaveFile::read(dir.filePath("missing")));
    }

    void oddSavesAreHarmless()
    {
        BoardStore store(memoryDb());
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C", "D"})));
        const auto list = [](const QString &name, const QJsonArray &items) { return QJsonObject{{"name", name}, {"items", items}}; };
        const QJsonObject group{{"title", "T"}, {"games", QJsonArray{id('C'), id('D')}}};
        // A game twice, an unknown list, and a group in the tray.
        QVERIFY(store.restore({{"lists", QJsonArray{list("S", {id('A'), id('A')}), list("Z", {id('B')}), list("tray", {group})}}, {"played", QJsonObject{}}}));
        QCOMPARE(show(store), "S: A | tray: C D B");
    }

    void badMovesChangeNothing()
    {
        BoardStore store(memoryDb());
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B"})));
        QVERIFY(store.move(id('A'), "S"));
        QVERIFY(!store.move(id('B'), "Z"));
        QVERIFY(!store.move(id('B'), "A", id('A'))); // A is in S
        QVERIFY(!store.move("steam:404", "S"));
        QCOMPARE(show(store), "S: A | tray: B");
    }

    void played()
    {
        BoardStore store(memoryDb());
        auto games = owned({"A", "B"});
        games[0].played = true;
        const auto state = [&] { return QString::number(store.game(id('A'))->played) + QString::number(store.game(id('B'))->played); };
        const auto sync = [&](bool a, bool b) {
            games[0].played = a;
            games[1].played = b;
            return store.upsertFromStore("steam", games).has_value();
        };
        QVERIFY(sync(true, false));
        QCOMPARE(state(), "10");
        QVERIFY(store.setPlayed(id('A'), false)); // the user's word wins, both ways
        QVERIFY(store.setPlayed(id('B'), true));
        QCOMPARE(state(), "01");
        QVERIFY(sync(true, false)); // and a sync doesn't change that
        QCOMPARE(state(), "01");
        QVERIFY(store.setPlayed(id('B'), false)); // back to what the store says...
        QCOMPARE(state(), "00");
        QVERIFY(sync(true, true)); // ...so new playtime counts
        QCOMPARE(state(), "01");
    }

    void settingAllTiersAtOnce()
    {
        BoardStore store(memoryDb());
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C", "D", "E"})));
        QVERIFY(store.move(id('E'), "S"));
        QVERIFY(store.move(id('D'), "C"));
        QVERIFY(store.setTiers({{"S", {id('B'), id('D'), "steam:404"}}, {"D", {id('A')}}})); // unknown ids are skipped
        QCOMPARE(show(store), "S: B D | D: A | tray: E C"); // E was ranked, so it's ahead of C
        QVERIFY(store.setTiers({}));
        QCOMPARE(show(store), "tray: B D A E C");
    }

    void clearingIncludesHiddenGames()
    {
        BoardStore store(memoryDb());
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B"})));
        QVERIFY(store.move(id('A'), "S"));
        QVERIFY(store.upsertFromStore("steam", owned({"B"}))); // A is gone for now
        QVERIFY(store.setTiers({}));
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B"})));
        QCOMPARE(show(store), "tray: A B");
    }

    void syncKeepsTheLists()
    {
        BoardStore store(memoryDb());
        QVERIFY(store.upsertFromStore("steam", owned({"A", "B", "C"})));
        for (const char c : {'C', 'B', 'A'})
            QVERIFY(store.move(id(c), "A"));
        auto renamed = owned({"A", "C", "X", "W"});
        renamed[0].title = "A2";
        QCOMPARE(*store.upsertFromStore("steam", renamed), (UpsertResult{2, 2, 1})); // B is gone
        QCOMPARE(show(store), "A: C A2 | tray: W X");
        QCOMPARE(*store.upsertFromStore("steam", owned({"A", "B", "C", "W", "X"})), (UpsertResult{0, 5, 0}));
        QCOMPARE(show(store), "A: C B A | tray: W X"); // and back in its spot
        QCOMPARE(store.game(id('B'))->imageUrl, "cover-66");
    }

    void emptyOrOtherStoreHidesNothing()
    {
        BoardStore store(memoryDb());
        QVERIFY(store.upsertFromStore("steam", owned({"A"})));
        QCOMPARE(*store.upsertFromStore("steam", {}), (UpsertResult{0, 0, 0}));
        QCOMPARE(*store.upsertFromStore("gog", {{"gog", "9", "G", "", ""}}), (UpsertResult{1, 0, 0}));
        QCOMPARE(show(store), "tray: A G");
    }

    void importsTheOldDatabaseOnce()
    {
        QTemporaryDir dir;
        const QString oldPath = dir.filePath("gameranker.sqlite"), path = dir.filePath("tierboard.sqlite");
        {
            auto old = QSqlDatabase::addDatabase("QSQLITE", "old");
            old.setDatabaseName(oldPath);
            QVERIFY(old.open());
            QSqlQuery q(old);
            QVERIFY(q.exec("CREATE TABLE games (id TEXT PRIMARY KEY, doc TEXT)"));
            QVERIFY(q.exec("CREATE TABLE accounts (store TEXT PRIMARY KEY, doc TEXT)"));
            QVERIFY(q.exec(R"(INSERT INTO games VALUES
                ('s:1', '{"store":"s","title":"none b","imageUrl":null}'), ('s:2', '{"store":"s","title":"None a","rating":5,"notes":"x","playtimeMinutes":0,"played":true}'),
                ('s:3', '{"store":"s","title":"8 unplaced","playNext":8,"playtimeMinutes":30}'), ('s:4', '{"store":"s","title":"8 second","playNext":8.0,"playNextOrder":2}'),
                ('s:5', '{"store":"s","title":"8 first","playNext":8,"playNextOrder":1,"imageUrl":"i","storeUrl":"u"}'),
                ('s:6', '{"store":"s","title":"10","playNext":10}'), ('s:7', '{"store":"s","title":"gone","playNext":9,"missingFromStore":true}'))"));
            QVERIFY(q.exec(R"(INSERT INTO accounts VALUES ('gog', '{"store":"gog","refreshToken":"r"}'))"));
        }
        QSqlDatabase::removeDatabase("old");
        QFile file(oldPath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto before = file.readAll();
        file.close();

        {
            auto db = Database::open(path, oldPath, "new1");
            QVERIFY2(db, db ? "" : qPrintable(db.error()));
            BoardStore store(*db);
            QCOMPARE(show(store), "tray: 10 8 first 8 second 8 unplaced None a none b");
            QCOMPARE(*store.game("s:5"), (Game{"s:5", "s", "8 first", "i", "u"}));
            QCOMPARE(AccountStore(*db).account("gog")->refreshToken, "r");
            QVERIFY(store.game("s:3")->played);  // playtime
            QVERIFY(store.game("s:2")->played);  // ticked by hand
            QVERIFY(!store.game("s:1")->played);
            QVERIFY(store.move("s:6", "S"));
            db->close();
        }
        QSqlDatabase::removeDatabase("new1");
        {
            auto db = Database::open(path, oldPath, "new2"); // reopening keeps the board
            QVERIFY(db);
            QCOMPARE(show(BoardStore(*db)), "S: 10 | tray: 8 first 8 second 8 unplaced None a none b");
            db->close();
        }
        QSqlDatabase::removeDatabase("new2");
        {
            // A board from before the played flag gets it from the old database, and keeps its ranking.
            auto db = Database::open(path, {}, "v1");
            QSqlQuery q(*db);
            for (const char *sql : {"DROP TABLE details", "DROP TABLE members", "DROP TABLE groups", "ALTER TABLE games DROP COLUMN played", "ALTER TABLE games DROP COLUMN store_played", "PRAGMA user_version = 1"})
                QVERIFY(q.exec(sql));
            q.finish();
            db->close();
        }
        QSqlDatabase::removeDatabase("v1");
        {
            auto db = Database::open(path, oldPath, "v2");
            QVERIFY2(db, db ? "" : qPrintable(db.error()));
            QCOMPARE(show(BoardStore(*db)), "S: 10 | tray: 8 first 8 second 8 unplaced None a none b");
            QVERIFY(BoardStore(*db).game("s:3")->played);
            QVERIFY(!BoardStore(*db).game("s:1")->played);
            db->close();
        }
        QSqlDatabase::removeDatabase("v2");
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), before); // the old one is never changed
        QVERIFY(Database::open(dir.filePath("other.sqlite"), dir.filePath("missing.sqlite"), "new3")); // nothing to import is fine
    }
};

// ---------------------------------------------------------------------------

class TitleSearchTest : public QObject
{
    Q_OBJECT
private slots:
    void matching()
    {
        const auto found = [](const char *text, const char *title) { return TitleSearch(QString::fromUtf8(text)).matches(QString::fromUtf8(title)); };
        QVERIFY(found("", "Anything"));
        QVERIFY(found("  ", "Anything"));
        QVERIFY(found("HALF", "Half-Life 2"));
        QVERIFY(found("life half", "Half-Life 2"));
        QVERIFY(found("half-life 2", "Half-Life 2"));
        QVERIFY(!found("half 3", "Half-Life 2"));
        QVERIFY(found("meiers civ", "Sid Meier's Civilization® V"));
        QVERIFY(found("thief 2", "Thief™ 2: The Metal Age"));
        QVERIFY(found("pokemon", "Pokémon"));
        QVERIFY(found("pokémon", "Pokemon"));
        QVERIFY(TitleSearch("™ !").isEmpty());
    }
};

// ---------------------------------------------------------------------------

class ReviewsTest : public QObject
{
    Q_OBJECT

    static QList<Game> games(int n)
    {
        QList<Game> l;
        for (int i = 0; i < n; ++i)
            l << Game{QString::number(i), "steam", "", "", ""};
        return l;
    }

private slots:
    void parsing()
    {
        const auto steam = Reviews::parseSteam(QJsonDocument::fromJson(R"([
            {"appid":70,"reviews":{"summary_filtered":{"review_count":100,"percent_positive":96}}},
            {"appid":71,"reviews":{"summary_filtered":{"review_count":0,"percent_positive":0}}}, {"appid":72}])").array());
        QCOMPARE(steam.keys(), QStringList("steam:70"));
        QCOMPARE(steam["steam:70"].positive, 0.96);
        QCOMPARE(Reviews::parseGog({{"value", 4.0}, {"count", 10}})->positive, 0.75);
        QVERIFY(!Reviews::parseGog({{"value", 0}, {"count", 0}}));
        QVERIFY(!Reviews::parseGog({}));
        QVERIFY(QUrlQuery(SteamStore::itemsUrl({"70", "71"}, {{"include_reviews", true}})).queryItemValue("input_json", QUrl::FullyDecoded).contains(R"({"appid":71})"));
    }

    void scoresAreRelativeToTheLibrary()
    {
        const int many = 100'000'000; // so that the average doesn't pull at them
        const auto scored = Reviews::score(games(5), {{"0", {0.51, many}}, {"1", {1.0, many}}, {"2", {0.5, many}}, {"3", {0.75, many}}});
        QStringList ids;
        for (const auto &s : scored)
            ids << s.game.id;
        QCOMPARE(ids, QStringList({"1", "3", "0", "2"})); // best first, without the one that has no reviews
        QCOMPARE(scored[0].relative, 1.0);
        QVERIFY(std::abs(scored[1].relative - 0.5) < 1e-4);
        QVERIFY(std::abs(scored[2].relative - 0.02) < 1e-4);
        QCOMPARE(scored[3].relative, 0.0);
        QCOMPARE(Reviews::percentText(Reviews::valueAt(scored, 0.5)), "75%");

        const auto tiers = Reviews::rank(scored, {0.8, 0.6, 0.4, 0.2});
        QCOMPARE(tiers["S"], QStringList("1"));
        QCOMPARE(tiers["B"], QStringList("3"));
        QCOMPARE(tiers["D"], QStringList({"0", "2"})); // 50% and 51% stay together
        QCOMPARE(Reviews::rank(scored, {scored[1].relative, 0.4, 0.4, 0})["S"], QStringList({"1", "3"})); // on the border counts as above it
    }

    void suggestedBordersAreEvenStepsOfTheSquare()
    {
        const auto tier = [](double relative) { return Reviews::tierIndex(relative, Reviews::SuggestedBorders); };
        for (int i = 0; i <= 100; ++i) {
            const double squared = i / 100.0 * i / 100.0;
            if (std::abs(std::remainder(squared, 0.2)) > 1e-9) // exactly on a border is down to rounding
                QCOMPARE(tier(i / 100.0), qMin(4, int((1 - squared) * 5)));
        }
        QCOMPARE(tier(1), 0);
        QCOMPARE(tier(0), 4);
    }

    void steamLabels()
    {
        const auto tier = [](int percent, int count) { return Reviews::labelTier({percent / 100.0, count}); };
        QCOMPARE(tier(95, 500), "S");
        QCOMPARE(tier(99, 499), "A");
        QCOMPARE(tier(94, 900000), "A");
        QCOMPARE(tier(80, 50), "A");
        QCOMPARE(tier(100, 49), "B");
        QCOMPARE(tier(79, 900000), "B");
        QCOMPARE(tier(70, 10), "B");
        QCOMPARE(tier(69, 900000), "C");
        QCOMPARE(tier(40, 10), "C");
        QCOMPARE(tier(39, 900000), "D");

        const ReviewScores scores{{"0", {0.95, 60}}, {"1", {0.94, 50000}}, {"2", {0.82, 50000}}, {"3", {0.97, 900}}, {"4", {0.5, 20}}};
        const auto scored = Reviews::scoreByLabels(games(6), scores);
        const auto tiers = Reviews::rank(scored, Reviews::LabelBorders);
        QCOMPARE(tiers["S"], QStringList("3"));
        QCOMPARE(tiers["A"], QStringList({"1", "0", "2"})); // 95% of 60 reviews says less than 94% of 50,000
        QCOMPARE(tiers["C"], QStringList("4"));
        QCOMPARE(tiers.size(), 3); // game 5 has no reviews
        QVERIFY(std::is_sorted(scored.begin(), scored.end(), [](const auto &a, const auto &b) { return a.relative > b.relative; }));
        // Moving the S border down takes the best of A first.
        QCOMPARE(Reviews::rank(scored, {scored[1].relative, 0.6, 0.4, 0.2})["S"], QStringList({"3", "1"}));
        QVERIFY(Reviews::scoreByLabels(games(3), {}).isEmpty());
    }

    void fewReviewsCountForLess()
    {
        const auto scored = Reviews::score(games(3), {{"0", {1.0, 5}}, {"1", {0.97, 50000}}, {"2", {0.70, 50000}}});
        QCOMPARE(scored.first().game.id, "1");
        QVERIFY(Reviews::score(games(3), {}).isEmpty());
        QCOMPARE(Reviews::score(games(1), {{"0", {0.6, 9}}}).first().relative, 1.0); // nothing to compare with
    }
};

// ---------------------------------------------------------------------------

class GameDetailsTest : public QObject
{
    Q_OBJECT
    /// With ' for ", as moc can't read long raw strings.
    static QJsonObject json(const QByteArray &text) { return QJsonDocument::fromJson(QByteArray(text).replace('\'', '"')).object(); }

private slots:
    void parsesSteam()
    {
        const auto item = json("{'appid':3900,'basic_info':{'developers':[{'name':'Firaxis Games'},{'name':'Aspyr'}]},"
            "'reviews':{'summary_filtered':{'review_count':2828,'percent_positive':92}},"
            "'release':{'steam_release_date':1161823860,'original_release_date':1130223600},"
            "'tags':[{'tagid':9},{'tagid':7},{'tagid':1741},{'tagid':1677},{'tagid':1670}],"
            "'screenshots':{'all_ages_screenshots':[{'filename':'steam/apps/3900/0000000712.jpg?t=1724341287'}]}}");
        const auto d = DetailsStore::parseSteam(item, {{9, "Strategy"}, {1741, "Turn-Based"}, {1677, "Turn-Based Strategy"}, {1670, "4X"}});
        QCOMPARE(d.year, 2005); // not 2006, when Steam started selling it
        QCOMPARE(d.developer, "Firaxis Games, Aspyr");
        QCOMPARE(d.genres, QStringList({"Strategy", "Turn-Based", "Turn-Based Strategy"}));
        QCOMPARE(d.reviews->count, 2828);
        QCOMPARE(d.screenshots,
                 QStringList("https://shared.fastly.steamstatic.com/store_item_assets/steam/apps/3900/0000000712.600x338.jpg?t=1724341287"));
        // Mature ones are listed apart, but belong in between.
        const auto mixed = DetailsStore::parseSteam(json("{'screenshots':{'all_ages_screenshots':[{'filename':'a.jpg','ordinal':0},{'filename':'c.jpg','ordinal':2}],"
                                                         "'mature_content_screenshots':[{'filename':'b.jpg','ordinal':1}]}}"), {});
        QCOMPARE(mixed.screenshots.size(), 3);
        QVERIFY(mixed.screenshots[1].endsWith("/b.600x338.jpg"));
        QCOMPARE(DetailsStore::parseSteam(json("{'screenshots':{'mature_content_screenshots':[{'filename':'b.jpg','ordinal':1}]}}"), {}).screenshots.size(), 1);

        GameDetails gaps;
        DetailsStore::addSteamAppDetails(gaps, json("{'release_date':{'date':'Oct 2, 2015'},'screenshots':[{'path_thumbnail':'https://t'}]}"));
        QCOMPARE(gaps.year, 2015);
        QCOMPARE(gaps.screenshots, QStringList("https://t"));
        DetailsStore::addSteamAppDetails(gaps, json("{'release_date':{'date':'1 Jan, 2020'},'screenshots':[{'path_thumbnail':'https://u'}]}"));
        QVERIFY(gaps.year == 2015 && gaps.screenshots == QStringList("https://t")); // only fills gaps
        GameDetails none;
        DetailsStore::addSteamAppDetails(none, json("{'release_date':{'date':'Coming soon'}}"));
        QVERIFY(none.year == 0 && none.screenshots.isEmpty());
        const auto nothing = DetailsStore::parseSteam({}, {});
        QVERIFY(nothing.year == 0 && nothing.developer.isEmpty() && nothing.genres.isEmpty() && !nothing.reviews);
    }

    void parsesGog()
    {
        const auto d = DetailsStore::parseGog(json("{'description':'Big <b>robots</b>','_embedded':{"
            "'product':{'globalReleaseDate':'2018-02-27T00:00:00+01:00','gogReleaseDate':'2019-03-06T16:00:00+01:00'},"
            "'developers':[{'name':'Subset Games'}],'tags':[{'name':'Strategy'},{'name':'Simulation'},{'name':'Sci-fi'},{'name':'Roguelike'}],"
            "'screenshots':[{'_links':{'self':{'href':'https://images.gog-statics.com/4b_{formatter}.jpg'}}}]}}"));
        QCOMPARE(d.year, 2018);
        QCOMPARE(d.developer, "Subset Games");
        QCOMPARE(d.genres, QStringList({"Strategy", "Simulation", "Sci-fi"}));
        QCOMPARE(d.screenshots, QStringList("https://images.gog-statics.com/4b_product_card_screenshot_748.jpg"));
        QVERIFY(DetailsStore::parseGog({}).screenshots.isEmpty());
    }

    void keepsDetails()
    {
        auto db = *Database::open(":memory:", {}, "details");
        BoardStore board(db);
        QVERIFY(board.upsertFromStore("steam", {{"steam", "1", "One", "", "", false}, {"steam", "2", "Two", "", "", false}}));
        DetailsStore store(nullptr, db);
        const auto games = board.board().last().items;
        const QList<Game> all(games.begin(), games.end());
        QCOMPARE(store.outdated(all).size(), 2);

        GameDetails d;
        d.year = 1999;
        d.genres = {"RPG", "\"Odd\", one"};
        d.reviews = ReviewScore{0.9, 40};
        d.screenshots = {"https://one", "https://two"};
        QVERIFY(store.save({{"steam:1", d}}));
        QCOMPARE(store.outdated(all).size(), 1);
        auto read = store.all().value("steam:1");
        QCOMPARE(read.genres, d.genres);
        QCOMPARE(read.screenshots, d.screenshots);
        QCOMPARE(read.reviews->positive, 0.9);

        d.year = 2000;
        QVERIFY(store.save({{"steam:1", d}}));
        QCOMPARE(store.all().value("steam:1").year, 2000);

        QVERIFY(store.saveReviews({{"steam:1", {0.5, 41}}, {"steam:2", {0.5, 9}}}));
        QCOMPARE(store.all().value("steam:1").reviews->count, 41);
        QCOMPARE(store.all().size(), 1); // reviews alone don't make a row look complete
        QVERIFY(!QJsonDocument(board.snapshot()).toJson().contains("https://one")); // not part of a save

        QSqlQuery q(db);
        QVERIFY(q.exec("UPDATE details SET fetched = fetched - 31 * 86400"));
        QCOMPARE(store.outdated(all).size(), 2);
    }
};

class AccountStoreTest : public QObject
{
    Q_OBJECT
private slots:
    void accountRoundTripKeepsUnknownFields()
    {
        AccountStore store(memoryDb());
        StoreAccount a;
        a.store = QStringLiteral("gog");
        a.refreshToken = QStringLiteral("r");
        a.accessTokenExpiresUtc = t0();
        a.extra = QJsonObject{{QStringLiteral("future"), true}};
        QVERIFY(store.saveAccount(a));

        auto loaded = store.account(QStringLiteral("gog"));
        QVERIFY(loaded);
        QCOMPARE(loaded->refreshToken, QStringLiteral("r"));
        QCOMPARE(loaded->accessTokenExpiresUtc, t0());
        QVERIFY(loaded->extra.value(u"future").toBool());

        QVERIFY(store.removeAccount(QStringLiteral("gog")));
        QVERIFY(!store.account(QStringLiteral("gog")));
        QVERIFY(!store.removeAccount(QStringLiteral("gog")));
    }

};

// ---------------------------------------------------------------------------

class StoreParsingTest : public QObject
{
    Q_OBJECT
private slots:
    void gogLoginSuccessUrl()
    {
        const QUrl ok(QStringLiteral("https://embed.gog.com/on_login_success?origin=client&code=abc-DEF_123"));
        QVERIFY(GogClient::isLoginSuccessUrl(ok));
        QCOMPARE(*GogClient::codeFromUrl(ok), QStringLiteral("abc-DEF_123"));

        QVERIFY(!GogClient::isLoginSuccessUrl(QUrl(QStringLiteral("https://login.gog.com/auth?x=1"))));
        QVERIFY(!GogClient::isLoginSuccessUrl(QUrl(QStringLiteral("https://evil.example/on_login_success?code=x"))));
        QVERIFY(!GogClient::codeFromUrl(QUrl(QStringLiteral("https://embed.gog.com/on_login_success?origin=client"))));
    }

    void gogLoginUrl()
    {
        const QUrl url = GogClient::loginUrl();
        QCOMPARE(url.host(), QStringLiteral("auth.gog.com"));
        QCOMPARE(QUrlQuery(url).queryItemValue(QStringLiteral("redirect_uri"), QUrl::FullyDecoded), GogClient::RedirectUri);
    }

    void gogImageUrl_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("expected");
        QTest::newRow("base") << "//images-1.gog-statics.com/abc123" << "https://images-1.gog-statics.com/abc123_196.jpg";
        QTest::newRow("full") << "https://images.gog-statics.com/x.png" << "https://images.gog-statics.com/x.png";
        QTest::newRow("empty") << "" << "";
    }
    void gogImageUrl()
    {
        QFETCH(QString, input);
        QFETCH(QString, expected);
        QCOMPARE(GogClient::normalizeImageUrl(input), expected);
        QCOMPARE(GogClient::largeImageUrl("https://i/abc_196.jpg"), "https://i/abc_1600.jpg");
        QCOMPARE(GogClient::largeImageUrl("https://steam/header.jpg?t=1"), "https://steam/header.jpg?t=1");
    }

    void gogStoreUrl()
    {
        QCOMPARE(GogClient::normalizeStoreUrl(QStringLiteral("/en/game/witcher_3")), QStringLiteral("https://www.gog.com/en/game/witcher_3"));
        QCOMPARE(GogClient::normalizeStoreUrl(QStringLiteral("game/x")), QStringLiteral("https://www.gog.com/game/x"));
        QCOMPARE(GogClient::normalizeStoreUrl(QStringLiteral("https://www.gog.com/game/y")), QStringLiteral("https://www.gog.com/game/y"));
    }

    void steamLoginUrls()
    {
        const QUrl login = SteamClient::loginUrl();
        QCOMPARE(login.host(), QStringLiteral("store.steampowered.com"));
        QCOMPARE(login.path(), QStringLiteral("/login/"));
        QVERIFY(!SteamClient::isSignedInUrl(login));
        QVERIFY(SteamClient::isSignedInUrl(QUrl(QStringLiteral("https://store.steampowered.com/account/"))));
        QVERIFY(!SteamClient::isSignedInUrl(QUrl(QStringLiteral("https://evil.example/account/"))));
        QVERIFY(!SteamClient::isSignedInUrl(QUrl(QStringLiteral("http://store.steampowered.com/account/"))));
    }

    void steamLibraryUrlRenewsTheSession()
    {
        const QUrl url = SteamClient::libraryUrl();
        QCOMPARE(url.host(), QStringLiteral("login.steampowered.com"));
        QCOMPARE(QUrlQuery(url).queryItemValue(QStringLiteral("redir"), QUrl::FullyDecoded),
                 QStringLiteral("https://steamcommunity.com/my/games/?tab=all"));
    }

    void steamLibrary()
    {
        auto library = SteamClient::parseLibrary(R"({"steamid":"76561197960287930","persona_name":"Rabscuttle","games":[
            {"appid":620,"name":"Portal 2","playtime_forever":812,"rtime_last_played":1700000000,"family_shared":false},
            {"appid":70,"name":"","playtime_forever":0},
            {"appid":10,"name":"Borrowed","playtime_forever":5,"family_shared":true}]})");
        QVERIFY(library);
        QCOMPARE(library->steamId, QStringLiteral("76561197960287930"));
        QCOMPARE(library->displayName, QStringLiteral("Rabscuttle"));
        QCOMPARE(library->games.size(), 2); // the family-shared game isn't owned
        const auto &portal = library->games[0];
        QCOMPARE(portal.storeId, QStringLiteral("620"));
        QCOMPARE(portal.title, QStringLiteral("Portal 2"));
        QVERIFY(portal.played);
        QCOMPARE(library->games[1].title, QStringLiteral("Steam app 70"));
        QVERIFY(!library->games[1].played);
    }

    void steamLibraryRejectsUnexpectedData()
    {
        QVERIFY(SteamClient::parseLibrary(R"({"steamid":"76561197960287930","games":[]})")); // really empty
        for (const QByteArray bad : {"", "<html>", R"({"games":[]})", R"({"steamid":"123","games":[]})",
                                     R"({"steamid":"76561197960287930"})",
                                     R"({"steamid":"76561197960287930","games":[{"id":620}]})"}) {
            auto r = SteamClient::parseLibrary(bad);
            QVERIFY(!r);
            QVERIFY(!r.error().contains(u"expired")); // must not be blamed on the sign-in
        }
    }

    void steamCovers()
    {
        auto games = QList<StoreGame>{steam("70", "Half-Life"), steam("2149010", "Little Nightmares Enhanced Edition"), steam("5", "Delisted")};
        SteamClient::useStoreCovers(games, QJsonDocument::fromJson(R"([
            {"appid":70,"assets":{"asset_url_format":"steam/apps/70/${FILENAME}?t=1","header":"header.jpg"}},
            {"appid":2149010,"assets":{"asset_url_format":"steam/apps/2149010/${FILENAME}?t=2","header":"8f1d/header.jpg"}}, {"appid":5}])").array());
        QCOMPARE(games[0].imageUrl, "cover-70"); // at the usual address: left alone
        QCOMPARE(games[1].imageUrl, "https://shared.fastly.steamstatic.com/store_item_assets/steam/apps/2149010/8f1d/header.jpg?t=2");
        QCOMPARE(games[2].imageUrl, "cover-5");
    }

    void steamSyncChecksTheAccount()
    {
        AccountStore accounts(memoryDb());
        StoreAccount a;
        a.store = QStringLiteral("steam");
        a.steamId = QStringLiteral("76561197960287930");
        QVERIFY(accounts.saveAccount(a));
        QNetworkAccessManager nam;
        SteamClient steam(&nam, &accounts);
        QString signedInAs = a.steamId;
        steam.setLibraryProvider([&](SteamClient::LibraryCallback done) { done(SteamClient::Library{signedInAs, {}, {}}); });
        bool ok = false;
        steam.fetchOwnedGames([&](GamesResult r) { ok = r.has_value(); });
        QVERIFY(ok);
        signedInAs = QStringLiteral("76561197960287931");
        steam.fetchOwnedGames([&](GamesResult r) { ok = r.has_value(); });
        QVERIFY(!ok);
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    int status = 0;
    {
        BoardStoreTest t;
        status |= QTest::qExec(&t, argc, argv);
    }
    {
        TitleSearchTest t;
        status |= QTest::qExec(&t, argc, argv);
    }
    {
        ReviewsTest t;
        status |= QTest::qExec(&t, argc, argv);
    }
    {
        GameDetailsTest t;
        status |= QTest::qExec(&t, argc, argv);
    }
    {
        AccountStoreTest t;
        status |= QTest::qExec(&t, argc, argv);
    }
    {
        StoreParsingTest t;
        status |= QTest::qExec(&t, argc, argv);
    }
    return status;
}

#include "tst_core.moc"
