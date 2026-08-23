#include "JwtUtil.h"
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QDateTime>
#include <QStringList>
#include <QVariant>
#include <QProcessEnvironment>

// 获取 JWT 密钥，优先从环境变量中获取，如果没有设置则使用默认值
QByteArray JwtUtil::getSecret()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QString envSecret = env.value("JWT_SECRET");
    if (!envSecret.isEmpty())
    {
        return envSecret.toUtf8();
    }
    return "my_secret_key";
}
// 生成 JWT Token
QString JwtUtil::generateToken(const QJsonObject& payload, int expireSeconds)
{
    // 获取 JWT 密钥
    QByteArray secret = getSecret();
	// 创建 JWT header和payload
    QJsonObject header;
    header["alg"] = "HS256";
    header["typ"] = "JWT";
    QJsonObject p = payload;
    p["iat"] = QDateTime::currentSecsSinceEpoch(); // Issued At Token的签发时间
	p["exp"] = QDateTime::currentSecsSinceEpoch() + expireSeconds; // Expiration Time Token的过期时间
	// 将 header 和 payload 转换为 Base64Url 编码
    QByteArray headerB64 = QJsonDocument(header).toJson(QJsonDocument::Compact).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    QByteArray payloadB64 = QJsonDocument(p).toJson(QJsonDocument::Compact).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
	// 拼接 header 和 payload，并使用 HMAC-SHA256 算法生成签名
    QByteArray data = headerB64 + "." + payloadB64;
    QByteArray signature = QMessageAuthenticationCode::hash(data, secret, QCryptographicHash::Sha256).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
	// 返回完整的 JWT Token
    return QString(data + "." + signature);
}
// 验证 JWT Token
JwtUtil::JwtVerifyResult JwtUtil::verifyToken(const QString& token, QJsonObject& outPayload)
{
    QByteArray secret = getSecret();
	// 按符号“.”将 token 拆分为 header、payload 和 signature
    QStringList parts = token.split('.');
    if (parts.size() != 3) return JwtVerifyResult::ERROR;
	// 重新计算签名并与 token 中的签名进行比较
    QByteArray data = QString(parts[0] + "." + parts[1]).toUtf8();
    QByteArray signature = QMessageAuthenticationCode::hash(data, secret, QCryptographicHash::Sha256).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    if (signature != parts[2].toUtf8()) return JwtVerifyResult::ERROR;
	// 解码 payload 并检查过期时间
    QByteArray payloadData = QByteArray::fromBase64(parts[1].toUtf8(), QByteArray::Base64UrlEncoding);
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(payloadData, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return JwtVerifyResult::ERROR;
    outPayload = doc.object();
    qint64 exp = outPayload["exp"].toVariant().toLongLong();
    if (QDateTime::currentSecsSinceEpoch() > exp) return JwtVerifyResult::Expired;

    return JwtVerifyResult::Success;
}
