#pragma once
#include <QString>
#include <QJsonObject>
#include <QByteArray>

class JwtUtil 
{
public:
    enum class JwtVerifyResult
    {
        Success,    // 验证通过
        Expired,    // Token 已过期
		ERROR   // 验证失败
    };
    static QByteArray getSecret();
    static QString generateToken(const QJsonObject& payload, int expireSeconds = 3600);
    static JwtVerifyResult verifyToken(const QString& token, QJsonObject& outPayload);
};
