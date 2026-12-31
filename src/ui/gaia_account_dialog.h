#pragma once

#include <QtWidgets/QDialog>

class QLabel;
class QLineEdit;
class QPushButton;
class StarLookupClient;

// Settings → Gaia account… (Feature-144): name and password of the observer's free account at
// the Gaia archive of ESA, and a test that logs in and out again.
class GaiaAccountDialog final : public QDialog
{
public:
    // client: for the test, when a test program supplies one.
    explicit GaiaAccountDialog(QWidget* parent = nullptr, StarLookupClient* client = nullptr);

private:
    void check();

    StarLookupClient* client_;
    QLineEdit *user_, *password_;
    QPushButton* test_;
    QLabel* status_;
};
