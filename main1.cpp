#include <iostream>
#include <string>
#include <vector>
#include <queue>
#include <stack>
#include <memory>
#include <algorithm>
#include <numeric>
#include <iomanip>
#include <sstream>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif

using namespace std;

bool echoInput = false;

enum class Stage { Layout, Check, Approval, Printing, PostPress, Packaging, Delivery, Done, Cancelled };

const char* stageName(Stage s) {
    static const char* names[] = {
        "Прийом макета", "Перевірка макета", "Узгодження з клієнтом", "Друк",
        "Післядрукарська обробка", "Упаковка", "Видача або доставка",
        "Завершено", "Скасовано"};
    return names[static_cast<int>(s)];
}

string readLine(const string& prompt) {
    string s;
    cout << prompt;
    if (!getline(cin, s)) {
        cout << "\nВведення завершено. Вихід з програми.\n";
        exit(0);
    }
    if (echoInput) cout << s << "\n";
    return s;
}

int readInt(const string& prompt, int lo, int hi) {
    while (true) {
        string s = readLine(prompt);
        try {
            size_t pos = 0;
            int v = stoi(s, &pos);
            if (pos == s.size() && v >= lo && v <= hi) return v;
        } catch (...) {
        }
        cout << "Помилка: введіть число від " << lo << " до " << hi << ".\n";
    }
}

bool askYes(const string& prompt) {
    return readInt(prompt + " (1 - так, 0 - ні): ", 0, 1) == 1;
}

class Product {
public:
    virtual ~Product() {}
    virtual string name() const = 0;
    virtual double unitPrice() const = 0;
    virtual int copiesPerSheet() const = 0;
    virtual int copiesPerBox() const = 0;
    virtual vector<string> postPressSteps() const = 0;
};

class BusinessCard : public Product {
public:
    string name() const override { return "Візитка"; }
    double unitPrice() const override { return 1.2; }
    int copiesPerSheet() const override { return 20; }
    int copiesPerBox() const override { return 500; }
    vector<string> postPressSteps() const override { return {"Різання", "Ламінація"}; }
};

class Booklet : public Product {
public:
    string name() const override { return "Буклет"; }
    double unitPrice() const override { return 4.5; }
    int copiesPerSheet() const override { return 2; }
    int copiesPerBox() const override { return 100; }
    vector<string> postPressSteps() const override { return {"Різання", "Фальцювання"}; }
};

class Poster : public Product {
public:
    string name() const override { return "Плакат"; }
    double unitPrice() const override { return 25.0; }
    int copiesPerSheet() const override { return 1; }
    int copiesPerBox() const override { return 20; }
    vector<string> postPressSteps() const override { return {"Підрізка країв"}; }
};

shared_ptr<Product> makeProduct(int type) {
    if (type == 1) return make_shared<BusinessCard>();
    if (type == 2) return make_shared<Booklet>();
    return make_shared<Poster>();
}

class Order {
public:
    int id;
    string client;
    shared_ptr<Product> product;
    int copies;
    string fileName;
    int dpi;
    string colorMode;
    bool bleed;
    bool returned;
    double total;
    double paid;
    Stage stage;
    size_t postPressDone;
    int boxes;
    string delivery;
    stack<string> history;

    Order(int id_, const string& client_, shared_ptr<Product> product_, int copies_)
        : id(id_), client(client_), product(product_), copies(copies_), dpi(0),
          bleed(false), returned(false), total(0), paid(0), stage(Stage::Layout),
          postPressDone(0), boxes(0) {}

    void log(const string& text) { history.push(text); }

    int sheetsNeeded() const {
        int per = product->copiesPerSheet();
        return (copies + per - 1) / per;
    }

    double calcPrice() const {
        double p = copies * product->unitPrice();
        if (copies >= 1000) p *= 0.9;
        return p;
    }

    void move(Stage s) {
        stage = s;
        log(string("Перехід на етап: ") + stageName(s));
    }
};

class Workshop {
public:
    vector<Order> orders;
    queue<int> printQueue;
    int paper = 500;
    int nextId = 1;

    int indexOf(int id) const {
        int lo = 0, hi = static_cast<int>(orders.size()) - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (orders[mid].id == id) return mid;
            if (orders[mid].id < id) lo = mid + 1;
            else hi = mid - 1;
        }
        return -1;
    }

    void removeFromQueue(int id) {
        queue<int> rest;
        while (!printQueue.empty()) {
            if (printQueue.front() != id) rest.push(printQueue.front());
            printQueue.pop();
        }
        printQueue = rest;
    }

    bool cancel(Order& o) {
        if (o.stage == Stage::Done || o.stage == Stage::Cancelled) {
            cout << "Замовлення вже закрите, скасувати не можна.\n";
            return false;
        }
        if (static_cast<int>(o.stage) >= static_cast<int>(Stage::PostPress)) {
            cout << "Скасувати не можна: друк уже виконано, папір витрачено.\n";
            return false;
        }
        if (o.stage == Stage::Printing) removeFromQueue(o.id);
        if (o.paid > 0) {
            ostringstream text;
            text << "Передоплату повернуто клієнту: " << fixed << setprecision(2) << o.paid << " грн";
            o.log(text.str());
            cout << text.str() << ".\n";
            o.paid = 0;
        }
        o.move(Stage::Cancelled);
        return true;
    }
};

bool formatOk(const string& file) {
    size_t dot = file.rfind('.');
    if (dot == string::npos) return false;
    string ext = file.substr(dot + 1);
    for (size_t i = 0; i < ext.size(); i++) ext[i] = static_cast<char>(tolower(static_cast<unsigned char>(ext[i])));
    return ext == "pdf" || ext == "ai" || ext == "tif" || ext == "tiff";
}

void askLayout(Order& o) {
    o.fileName = readLine("Назва файлу макета (наприклад, maket.pdf): ");
    o.dpi = readInt("Роздільна здатність, dpi (72-1200): ", 72, 1200);
    o.colorMode = readInt("Колірний режим (1 - CMYK, 2 - RGB): ", 1, 2) == 1 ? "CMYK" : "RGB";
    o.bleed = askYes("Є вильоти під обрізку 3 мм?");
}

class StageHandler {
public:
    virtual ~StageHandler() {}
    virtual bool run(Order& o, Workshop& w) = 0;
};

class LayoutStage : public StageHandler {
public:
    bool run(Order& o, Workshop&) override {
        if (o.returned || !formatOk(o.fileName)) {
            if (!formatOk(o.fileName)) cout << "Формат файлу не підходить (потрібно pdf, ai, tif або tiff).\n";
            else cout << "Макет повернуто клієнту на доопрацювання.\n";
            if (!askYes("Клієнт надіслав новий макет?")) {
                cout << "Процес зупинено: без нового макета рухатись далі не можна.\n";
                return false;
            }
            askLayout(o);
            o.returned = false;
            o.log("Отримано новий макет: " + o.fileName);
        }
        if (!formatOk(o.fileName)) {
            cout << "Формат і далі не підходить. Етап не пройдено.\n";
            o.log("Макет не прийнято: неправильний формат");
            return false;
        }
        cout << "Макет " << o.fileName << " прийнято.\n";
        o.log("Макет прийнято: " + o.fileName);
        o.move(Stage::Check);
        return true;
    }
};

class CheckStage : public StageHandler {
public:
    bool run(Order& o, Workshop&) override {
        bool dpiOk = o.dpi >= 300;
        bool colorOk = o.colorMode == "CMYK";
        bool bleedOk = o.bleed;
        cout << "Перевірка макета:\n";
        cout << "  Роздільна здатність не менше 300 dpi: " << (dpiOk ? "так" : "НІ") << " (" << o.dpi << ")\n";
        cout << "  Колірний режим CMYK: " << (colorOk ? "так" : "НІ") << " (" << o.colorMode << ")\n";
        cout << "  Вильоти під обрізку: " << (bleedOk ? "так" : "НІ") << "\n";
        if (dpiOk && colorOk && bleedOk) {
            o.log("Технічна перевірка пройдена");
            o.move(Stage::Approval);
            return true;
        }
        cout << "Перевірку не пройдено. Макет повертається клієнту.\n";
        o.returned = true;
        o.log("Перевірка не пройдена, макет повернуто клієнту");
        o.move(Stage::Layout);
        return false;
    }
};

class ApprovalStage : public StageHandler {
public:
    bool run(Order& o, Workshop& w) override {
        cout << fixed << setprecision(2);
        cout << "Вартість замовлення: " << o.total << " грн";
        if (o.copies >= 1000) cout << " (знижка 10% за тираж від 1000)";
        cout << "\nПередоплата 50%: " << o.total * 0.5 << " грн\n";
        cout << "1 - Клієнт погоджує і вносить передоплату\n";
        cout << "2 - Клієнт просить правки макета\n";
        cout << "3 - Клієнт відмовляється\n";
        cout << "0 - Рішення ще немає\n";
        int c = readInt("Вибір: ", 0, 3);
        if (c == 1) {
            o.paid = o.total * 0.5;
            o.log("Клієнт погодив, передоплата внесена");
            w.printQueue.push(o.id);
            o.move(Stage::Printing);
            cout << "Замовлення додано в чергу друку.\n";
            return true;
        }
        if (c == 2) {
            o.returned = true;
            o.log("Клієнт просить правки макета");
            o.move(Stage::Layout);
            return false;
        }
        if (c == 3) {
            o.log("Клієнт відмовився від замовлення");
            o.move(Stage::Cancelled);
            return false;
        }
        cout << "Рішення немає, замовлення чекає на узгодження.\n";
        return false;
    }
};

class PrintingStage : public StageHandler {
public:
    bool run(Order& o, Workshop& w) override {
        if (w.printQueue.empty() || w.printQueue.front() != o.id) {
            if (w.printQueue.empty()) cout << "Друк неможливий: замовлення немає в черзі друку.\n";
            else cout << "Друк неможливий: у черзі раніше йде замовлення №" << w.printQueue.front() << ".\n";
            return false;
        }
        int need = o.sheetsNeeded();
        if (w.paper < need) {
            cout << "Друк неможливий: не вистачає паперу (потрібно " << need
                 << " арк., на складі " << w.paper << " арк.). Поповніть склад.\n";
            return false;
        }
        w.paper -= need;
        w.printQueue.pop();
        o.log("Надруковано, витрачено аркушів: " + to_string(need));
        cout << "Друк виконано. Витрачено аркушів: " << need << ", залишок на складі: " << w.paper << ".\n";
        o.postPressDone = 0;
        o.move(Stage::PostPress);
        return true;
    }
};

class PostPressStage : public StageHandler {
public:
    bool run(Order& o, Workshop&) override {
        vector<string> steps = o.product->postPressSteps();
        cout << "Крок " << o.postPressDone + 1 << " з " << steps.size() << ": " << steps[o.postPressDone] << "\n";
        if (!askYes("Крок виконано?")) {
            cout << "Пропустити крок не можна. Етап залишається відкритим.\n";
            return false;
        }
        o.log("Виконано: " + steps[o.postPressDone]);
        o.postPressDone++;
        if (o.postPressDone < steps.size()) {
            cout << "Є ще кроки обробки.\n";
            return false;
        }
        o.move(Stage::Packaging);
        return true;
    }
};

class PackagingStage : public StageHandler {
public:
    bool run(Order& o, Workshop&) override {
        int per = o.product->copiesPerBox();
        o.boxes = (o.copies + per - 1) / per;
        cout << "Потрібно коробок: " << o.boxes << " (по " << per << " шт. у коробці)\n";
        if (!askYes("Замовлення упаковано?")) {
            cout << "Упаковка не завершена.\n";
            return false;
        }
        o.log("Упаковано, коробок: " + to_string(o.boxes));
        o.move(Stage::Delivery);
        return true;
    }
};

class DeliveryStage : public StageHandler {
public:
    bool run(Order& o, Workshop&) override {
        cout << "1 - Самовивіз\n2 - Доставка кур'єром\n";
        int c = readInt("Спосіб: ", 1, 2);
        if (c == 2) {
            string address = readLine("Адреса доставки: ");
            if (address.empty()) {
                cout << "Доставка неможлива без адреси.\n";
                return false;
            }
            o.delivery = "Кур'єр, " + address;
        } else {
            o.delivery = "Самовивіз";
        }
        cout << fixed << setprecision(2);
        cout << "До сплати залишилось: " << o.total - o.paid << " грн\n";
        if (!askYes("Клієнт сплатив залишок?")) {
            cout << "Видача неможлива до повної оплати.\n";
            return false;
        }
        o.paid = o.total;
        o.log("Оплата завершена");
        o.log(c == 2 ? "Передано в доставку" : "Видано клієнту");
        o.move(Stage::Done);
        return true;
    }
};

class Process {
    vector<unique_ptr<StageHandler>> handlers;

public:
    Process() {
        handlers.push_back(make_unique<LayoutStage>());
        handlers.push_back(make_unique<CheckStage>());
        handlers.push_back(make_unique<ApprovalStage>());
        handlers.push_back(make_unique<PrintingStage>());
        handlers.push_back(make_unique<PostPressStage>());
        handlers.push_back(make_unique<PackagingStage>());
        handlers.push_back(make_unique<DeliveryStage>());
    }

    bool step(Order& o, Workshop& w) {
        if (o.stage == Stage::Done || o.stage == Stage::Cancelled) {
            cout << "Замовлення закрите (" << stageName(o.stage) << "), етапів більше немає.\n";
            return false;
        }
        cout << "\n--- Етап: " << stageName(o.stage) << " ---\n";
        return handlers[static_cast<int>(o.stage)]->run(o, w);
    }
};

bool before(const Order* a, const Order* b, int key) {
    if (key == 1) return a->id < b->id;
    if (key == 2) return a->copies > b->copies;
    return a->total > b->total;
}

void insertionSort(vector<const Order*>& v, int key) {
    for (size_t i = 1; i < v.size(); i++) {
        const Order* x = v[i];
        int j = static_cast<int>(i) - 1;
        while (j >= 0 && before(x, v[j], key)) {
            v[j + 1] = v[j];
            j--;
        }
        v[j + 1] = x;
    }
}

class Menu {
    Workshop shop;
    Process process;

    void printShort(const Order& o) const {
        cout << "№" << o.id << " | " << o.client << " | " << o.product->name() << " | "
             << o.copies << " шт. | " << fixed << setprecision(2) << o.total << " грн | "
             << stageName(o.stage) << "\n";
    }

    void printCard(const Order& o) const {
        cout << "\nЗамовлення №" << o.id << "\n";
        cout << "Клієнт: " << o.client << "\n";
        cout << "Продукція: " << o.product->name() << ", тираж " << o.copies << " шт.\n";
        cout << "Макет: " << o.fileName << ", " << o.dpi << " dpi, " << o.colorMode
             << ", вильоти: " << (o.bleed ? "є" : "немає") << "\n";
        cout << fixed << setprecision(2);
        cout << "Сума: " << o.total << " грн, сплачено: " << o.paid << " грн\n";
        cout << "Етап: " << stageName(o.stage) << "\n";
        if (!o.delivery.empty()) cout << "Видача: " << o.delivery << "\n";
        stack<string> tmp = o.history;
        int n = static_cast<int>(tmp.size());
        cout << "Історія (від останньої події до першої):\n";
        while (!tmp.empty()) {
            cout << "  " << n-- << ". " << tmp.top() << "\n";
            tmp.pop();
        }
    }

    Order* chooseOrder() {
        if (shop.orders.empty()) {
            cout << "Замовлень ще немає.\n";
            return nullptr;
        }
        int id = readInt("Номер замовлення: ", 1, 1000000);
        int idx = shop.indexOf(id);
        if (idx < 0) {
            cout << "Замовлення з таким номером не знайдено.\n";
            return nullptr;
        }
        return &shop.orders[idx];
    }

    void addOrder() {
        string client = readLine("Ім'я клієнта: ");
        if (client.empty()) {
            cout << "Ім'я клієнта не може бути порожнім.\n";
            return;
        }
        cout << "Вид продукції: 1 - Візитка, 2 - Буклет, 3 - Плакат\n";
        int type = readInt("Вибір: ", 1, 3);
        int copies = readInt("Тираж (1-10000): ", 1, 10000);
        Order o(shop.nextId++, client, makeProduct(type), copies);
        askLayout(o);
        o.total = o.calcPrice();
        o.log("Замовлення створено, отримано макет: " + o.fileName);
        shop.orders.push_back(o);
        cout << "Створено замовлення №" << o.id << ".\n";
    }

    void addTestData() {
        struct Sample { const char* client; int type; int copies; const char* file; int dpi; const char* color; bool bleed; };
        Sample samples[] = {
            {"Іван Петренко", 1, 500, "vizytky.pdf", 300, "CMYK", true},
            {"ТОВ Світанок", 2, 1200, "buklet.pdf", 300, "CMYK", true},
            {"Марія Коваль", 3, 10, "poster.png", 150, "RGB", false}};
        for (const Sample& s : samples) {
            Order o(shop.nextId++, s.client, makeProduct(s.type), s.copies);
            o.fileName = s.file;
            o.dpi = s.dpi;
            o.colorMode = s.color;
            o.bleed = s.bleed;
            o.total = o.calcPrice();
            o.log(string("Замовлення створено, отримано макет: ") + s.file);
            shop.orders.push_back(o);
        }
        cout << "Додано 3 тестові замовлення.\n";
    }

    void showAll() const {
        if (shop.orders.empty()) {
            cout << "Замовлень ще немає.\n";
            return;
        }
        for (const Order& o : shop.orders) printShort(o);
    }

    void showQueue() const {
        queue<int> q = shop.printQueue;
        if (q.empty()) {
            cout << "Черга друку порожня.\n";
            return;
        }
        cout << "Черга друку (перше в списку друкується першим):\n";
        int pos = 1;
        while (!q.empty()) {
            cout << "  " << pos++ << ". замовлення №" << q.front() << "\n";
            q.pop();
        }
    }

    void paperMenu() {
        cout << "Папір на складі: " << shop.paper << " арк.\n";
        int add = readInt("Скільки аркушів додати (0 - нічого): ", 0, 10000);
        shop.paper += add;
        if (add > 0) cout << "Склад поповнено, тепер " << shop.paper << " арк.\n";
    }

    void searchMenu() const {
        cout << "1 - Пошук за номером, 2 - Пошук за іменем клієнта\n";
        int c = readInt("Вибір: ", 1, 2);
        if (c == 1) {
            int id = readInt("Номер замовлення: ", 1, 1000000);
            int idx = shop.indexOf(id);
            if (idx < 0) cout << "Не знайдено.\n";
            else printShort(shop.orders[idx]);
            return;
        }
        string part = readLine("Частина імені клієнта: ");
        bool found = false;
        for (const Order& o : shop.orders) {
            if (o.client.find(part) != string::npos) {
                printShort(o);
                found = true;
            }
        }
        if (!found) cout << "Не знайдено.\n";
    }

    void sortMenu() const {
        cout << "Сортувати: 1 - за номером, 2 - за тиражем (спадання), 3 - за сумою (спадання)\n";
        int key = readInt("Вибір: ", 1, 3);
        vector<const Order*> v;
        for (const Order& o : shop.orders) v.push_back(&o);
        insertionSort(v, key);
        if (v.empty()) cout << "Замовлень ще немає.\n";
        for (const Order* o : v) printShort(*o);
    }

    void statistics() const {
        if (shop.orders.empty()) {
            cout << "Замовлень ще немає.\n";
            return;
        }
        cout << fixed << setprecision(2);
        cout << "Усього замовлень: " << shop.orders.size() << "\n";
        for (int s = 0; s <= static_cast<int>(Stage::Cancelled); s++) {
            long n = count_if(shop.orders.begin(), shop.orders.end(),
                              [s](const Order& o) { return static_cast<int>(o.stage) == s; });
            if (n > 0) cout << "  " << stageName(static_cast<Stage>(s)) << ": " << n << "\n";
        }
        double income = accumulate(shop.orders.begin(), shop.orders.end(), 0.0,
                                   [](double sum, const Order& o) { return sum + (o.stage == Stage::Done ? o.total : 0.0); });
        double avg = accumulate(shop.orders.begin(), shop.orders.end(), 0.0,
                                [](double sum, const Order& o) { return sum + o.copies; }) / shop.orders.size();
        auto biggest = max_element(shop.orders.begin(), shop.orders.end(),
                                   [](const Order& a, const Order& b) { return a.total < b.total; });
        cout << "Дохід із завершених замовлень: " << income << " грн\n";
        cout << "Середній тираж: " << avg << " шт.\n";
        cout << "Найдорожче замовлення: №" << biggest->id << " на " << biggest->total << " грн\n";
    }

    void printMenu() const {
        cout << "\n===== МЕНЮ: типографія =====\n"
             << "1 - Нове замовлення (прийом макета)\n"
             << "2 - Список замовлень\n"
             << "3 - Картка замовлення та історія\n"
             << "4 - Виконати наступний етап\n"
             << "5 - Скасувати замовлення\n"
             << "6 - Черга друку\n"
             << "7 - Склад паперу\n"
             << "8 - Пошук замовлення\n"
             << "9 - Сортування замовлень\n"
             << "10 - Статистика\n"
             << "11 - Додати тестові замовлення\n"
             << "0 - Вихід\n";
    }

public:
    void run() {
        while (true) {
            printMenu();
            int c = readInt("Ваш вибір: ", 0, 11);
            if (c == 0) {
                cout << "Роботу завершено.\n";
                return;
            }
            Order* o = nullptr;
            switch (c) {
            case 1: addOrder(); break;
            case 2: showAll(); break;
            case 3:
                o = chooseOrder();
                if (o) printCard(*o);
                break;
            case 4:
                o = chooseOrder();
                if (o) {
                    bool moved = process.step(*o, shop);
                    cout << (moved ? "Результат: перехід виконано. " : "Результат: етап не завершено. ")
                         << "Поточний етап: " << stageName(o->stage) << "\n";
                }
                break;
            case 5:
                o = chooseOrder();
                if (o && shop.cancel(*o)) cout << "Замовлення №" << o->id << " скасовано.\n";
                break;
            case 6: showQueue(); break;
            case 7: paperMenu(); break;
            case 8: searchMenu(); break;
            case 9: sortMenu(); break;
            case 10: statistics(); break;
            case 11: addTestData(); break;
            }
        }
    }
};

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], "--echo") == 0) echoInput = true;
    Menu menu;
    menu.run();
    return 0;
}
