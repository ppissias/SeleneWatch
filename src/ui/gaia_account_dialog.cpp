#include "ui/gaia_account_dialog.h"

#include "settings/gaia_account.h"
#include "ui/star_lookup_client.h"
#include "ui/widgets/control_help.h"

#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>

GaiaAccountDialog::GaiaAccountDialog(QWidget* parent, StarLookupClient* client)
    : QDialog(parent), client_(client ? client : new StarLookupClient(this))
{
    setObjectName("gaiaAccountDialog");
    setWindowTitle("Gaia account");
    setMinimumWidth(460);
    auto* form = new QFormLayout(this);
    auto* about = new QLabel("Optional. SeleneWatch looks up the star of an occultation in Gaia DR3. With your free account at the "
        "<a href='https://gea.esac.esa.int/archive/'>Gaia archive of ESA</a> it asks this archive first, which often answers faster then. Without one, it asks without a name.");
    about->setWordWrap(true);
    about->setOpenExternalLinks(true);
    form->addRow(about);
    const GaiaAccount saved = savedGaiaAccount();
    user_ = new QLineEdit(saved.user);
    user_->setObjectName("gaiaUser");
    user_->setToolTip("The name of your account at the Gaia archive of ESA. It is sent only to this archive.");
    password_ = new QLineEdit(saved.password);
    password_->setObjectName("gaiaPassword");
    password_->setEchoMode(QLineEdit::Password);
    password_->setToolTip("Windows keeps it encrypted for your Windows account on this computer. It is sent only to the Gaia archive of ESA, over an encrypted connection.");
    form->addRow("Name", user_);
    form->addRow("Password", password_);
    test_ = new QPushButton("Test");
    test_->setObjectName("gaiaTest");
    test_->setAutoDefault(false);
    test_->setToolTip("Logs in to the Gaia archive with this account and out again. Nothing else is asked.");
    form->addRow("", test_);
    status_ = new QLabel;
    status_->setObjectName("gaiaStatus");
    status_->setWordWrap(true);
    status_->setTextFormat(Qt::PlainText);
    status_->setMinimumHeight(2 * status_->fontMetrics().lineSpacing());
    form->addRow("", status_);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(test_, &QPushButton::clicked, this, &GaiaAccountDialog::check);
    connect(client_, &StarLookupClient::accountChecked, this, [this](bool, const QString& text) {
        test_->setEnabled(true);
        status_->setText(text);
    });
    for (auto* edit : {user_, password_}) connect(edit, &QLineEdit::textEdited, this, [this] { status_->clear(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        const GaiaAccount account{user_->text().trimmed(), password_->text()};
        if (saveGaiaAccount(account)) return accept();
        status_->setText("The password could not be encrypted, so it was not saved.");
    });
    installControlHelp(this);
}

void GaiaAccountDialog::check()
{
    const GaiaAccount account{user_->text().trimmed(), password_->text()};
    if (!account.complete())
    {
        status_->setText("Enter the name and the password.");
        return;
    }
    test_->setEnabled(false);
    status_->setText("Asking the Gaia archive…");
    client_->checkAccount(account);
}
