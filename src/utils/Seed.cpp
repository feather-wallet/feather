// SPDX-License-Identifier: BSD-3-Clause
// SPDX-FileCopyrightText: The Monero Project

#include "Seed.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QPasswordDigestor>

#include "constants.h"
#include "monero_seed/monero_seed.hpp"
#include "monero_seed/wordlist.hpp"
#include "polyseed/polyseed.h"
#include "utils/AppData.h"
#include "crypto/crypto.h"
#include "mnemonics/electrum-words.h"

#include <sstream>
#include <utility>
#include <iomanip>

Seed::Seed(Type type, NetworkType::Type networkType, QString language, const char* secret)
    : type(type)
    , networkType(networkType)
    , language(std::move(language))
{
    // We only support the creation of Polyseeds
    if (this->type != Type::POLYSEED) {
        this->errorString = "Unsupported seed type";
        return;
    }

    // We only support the creation of English language seeds for now.
    if (this->language != "English") {
        this->errorString = "Unsupported seed language";
        return;
    }

    this->time = std::time(nullptr);

    try {
        polyseed::data seed(POLYSEED_MONERO);

        if (secret) {
            seed.create_from_secret(0, secret);
        } else {
            seed.create(0);
        }

        uint8_t key[32];
        seed.keygen(&key, sizeof(key));

        std::stringstream keyStream;
        for (unsigned char i : key) {
            keyStream << std::hex << std::setfill('0') << std::setw(2) << (int)i;
        }

        std::string phrase;
        seed.encode(polyseed::get_lang_by_name("English"), phrase);

        this->mnemonic = QString::fromStdString(phrase).split(" ");
        this->spendKey = QString::fromStdString(keyStream.str());
    }
    catch (const std::exception &e) {
        this->errorString = QString::fromStdString(e.what());
        return;
    }

    // Basic check against seed library implementation issues
    if (m_insecureSeeds.contains(this->spendKey)) {
        this->errorString = "Insecure spendkey";
        return;
    }

    this->setRestoreHeight();
}

Seed::Seed(Type type, QStringList mnemonic, NetworkType::Type networkType)
    : type(type), mnemonic(std::move(mnemonic)), networkType(networkType)
{
    if (m_seedLength[this->type] != this->mnemonic.length()) {
        if (this->type == Seed::Type::MONERO && this->mnemonic.length() == 24) {
            qDebug() << "Loaded legacy seed without checksum";
        }
        else if (this->type == Seed::Type::TREZOR && (this->mnemonic.length() == 12 || this->mnemonic.length() == 18)) {
            qDebug() << "Loaded short Trezor seed";
        }
        else {
            this->errorString = "Invalid seed length";
            return;
        }
    }

    if (this->type == Type::POLYSEED) {
        try {
            polyseed::data seed(POLYSEED_MONERO);
            auto lang = seed.decode(this->mnemonic.join(" ").toStdString().c_str());

            uint8_t key[32];
            seed.keygen(&key, sizeof(key));

            std::stringstream keyStream;
            for (unsigned char i : key) {
                keyStream << std::hex << std::setfill('0') << std::setw(2) << (int)i;
            }
            this->spendKey = QString::fromStdString(keyStream.str());

            this->time = seed.birthday();
            this->setRestoreHeight();

            this->encrypted = seed.encrypted();
        }
        catch (const std::exception &e) {
            this->errorString = e.what();
            return;
        }
    }

    if (this->type == Type::TEVADOR) {
        try {
            monero_seed seed(this->mnemonic.join(" ").toStdString(), constants::coinName);

            this->time = seed.date();
            this->setRestoreHeight();

            std::stringstream buffer;
            buffer << seed.key();
            this->spendKey = QString::fromStdString(buffer.str());

            // Tevador style seeds have built-in error correction
            // Any word can be replaced with 'xxxx' to recover the original word
            this->correction = QString::fromStdString(seed.correction());
            if (!this->correction.isEmpty()) {
                buffer.str(std::string());
                buffer << seed;
                int index = this->mnemonic.indexOf("xxxx");
                this->mnemonic.replace(index, this->correction);
            }
        }
        catch (const std::exception &e) {
            this->errorString = e.what();
            return;
        }
    }

    if (this->type == Type::MONERO) {
        crypto::secret_key recovery_key;
        std::string old_language;
        if (!crypto::ElectrumWords::words_to_bytes(this->mnemonic.join(" ").toStdString(), recovery_key, old_language)) {
            if (this->mnemonic.length() == 25) {
                this->errorString = "Invalid checksum word";
            }
            else {
                this->errorString = "Invalid seed";
            }
            return;
        }
    }

    if (this->type == Type::TREZOR) {
        for (auto &word : this->mnemonic) {
            word = word.toLower();
        }

        if (!this->isBip39ChecksumValid()) {
            this->errorString = "Invalid checksum word";
            return;
        }

        this->setTrezorPassphrase("");
    }
}

// The last word of a BIP39 seed ends with one checksum bit for every three words.
bool Seed::isBip39ChecksumValid() const {
    QByteArray data;
    int buffer = 0;
    int bits = 0;

    for (const auto &word : this->mnemonic) {
        int index = wordlist::english.parse(word.toStdString());
        if (index < 0) {
            return false;
        }

        buffer = (buffer << 11) | index;
        bits += 11;
        while (bits >= 8) {
            bits -= 8;
            data.append(static_cast<char>(buffer >> bits));
            buffer &= (1 << bits) - 1;
        }
    }

    // 24 words end on a full byte, which is the checksum. With 12 and 18 words it is what is left in the buffer.
    int checksumBits = this->mnemonic.length() / 3;
    int checksum = buffer;
    if (bits == 0) {
        checksum = static_cast<unsigned char>(data.back());
        data.chop(1);
    }

    auto hash = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
    return checksum == static_cast<unsigned char>(hash[0]) >> (8 - checksumBits);
}

// A Trezor derives the spend key from the BIP39 seed with SLIP-0010 for ed25519, path m/44'/128'/0'.
void Seed::setTrezorPassphrase(const QString &passphrase) {
    QByteArray salt = "mnemonic" + passphrase.normalized(QString::NormalizationForm_KD).toUtf8();
    QByteArray seed = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha512, this->mnemonic.join(" ").toUtf8(), salt, 2048, 64);

    // The first half is the private key, the second half is the chain code
    QByteArray node = QMessageAuthenticationCode::hash(seed, "ed25519 seed", QCryptographicHash::Sha512);
    for (int index : {44, 128, 0}) {
        QByteArray child = QByteArray(1, '\0') + node.left(32) + QByteArray::fromHex("800000") + static_cast<char>(index);
        node = QMessageAuthenticationCode::hash(child, node.right(32), QCryptographicHash::Sha512);
    }

    this->spendKey = node.left(32).toHex();
}

void Seed::setRestoreHeight(int height) {
    auto now = std::time(nullptr);
    auto nowClearance = 3600 * 24;
    auto currentBlockHeight = appData()->restoreHeights[this->networkType]->dateToHeight(now - nowClearance);
    if (height >= currentBlockHeight + nowClearance) {
        qWarning() << "unrealistic restore height detected, setting to current blockheight instead: " << currentBlockHeight;
        this->restoreHeight = currentBlockHeight;
    } else {
        this->restoreHeight = height;
    }
}

void Seed::setRestoreHeight() {
    // Ignore the embedded restore date, new wallets should sync from the current block height.
    this->restoreHeight = appData()->restoreHeights[networkType]->dateToHeight(this->time);
}

Seed::Seed() = default;