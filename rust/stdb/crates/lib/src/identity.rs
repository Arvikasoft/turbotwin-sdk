use crate::db::auth::StAccess;
use crate::from_hex_pad;
use blake3;
use core::mem;
use spacetimedb_bindings_macro::{Deserialize, Serialize};
use spacetimedb_sats::hex::HexString;
use spacetimedb_sats::{impl_st, u256, AlgebraicType, AlgebraicValue};
use std::sync::Arc;
use std::{fmt, str::FromStr};

pub type RequestId = u32;

/// Set of permissions the SQL engine may ask for.
pub enum SqlPermission {
    /// Read permissions given the [StAccess] of a table.
    ///
    /// [StAccess] must be passed in order to allow external implementations
    /// to fail compilation should the [StAccess] enum ever gain additional
    /// variants. Implementations should always do an exhaustive match thus.
    ///
    /// [SqlAuthorization::has_sql_permission] must return true if
    /// [StAccess::Public].
    Read(StAccess),
    /// Write access, i.e. executing DML.
    Write,
    /// If granted, no row limit checks will be performed for subscription queries.
    ExceedRowLimit,
    /// RLS does not apply to database owners (for some definition of owner).
    /// If the subject qualifies as an owner, the permission should be granted.
    BypassRLS,
    /// fork: read of temporal history — time-travel SQL
    /// (`Statement::TemporalSelect`) and websocket replay sessions.
    ///
    /// Owners always hold it (see `owner_permissions`). Any other caller needs the
    /// `temporal:read` scope in its token. That is why temporal history is a
    /// *distinct* permission and not plain read.
    TemporalRead,
    /// fork: read of PRIVATE-table temporal history.
    ///
    /// Strictly stronger than [`SqlPermission::TemporalRead`]: every grantor is expected
    /// to grant that one too. Owners always hold it (see `owner_permissions`); any other
    /// caller needs the `temporal:admin` scope in its token. `temporal:read` covers
    /// public-table history only.
    TemporalReadPrivate,
    /// fork: per-table read veto on ONE private table, named by its canonical name
    /// (aliases are resolved before the question is asked).
    ///
    /// Asked only by [`AuthCtx::has_table_read_access`], only for a [`StAccess::Private`]
    /// table, and only after [`SqlPermission::Read`] of `Private` has passed. `true` means
    /// the grantor has no per-table policy; `false` hides that one table everywhere (live,
    /// history, subscriptions) as if it did not exist. A grantor that never answers it
    /// (a `matches!` that omits it) hides every private table: fail closed.
    // fork: a Box<str> allocates once per private-table resolution at compile time; a
    // lifetime on SqlPermission would break closure inference at every grantor.
    ReadPrivateTable(Box<str>),
}

/// Types than can grant or deny [SqlPermission]s.
pub trait SqlAuthorization {
    /// Returns `true` if permission `p` is granted, `false` otherwise.
    fn has_sql_permission(&self, p: SqlPermission) -> bool;
}

impl<T: Fn(SqlPermission) -> bool> SqlAuthorization for T {
    fn has_sql_permission(&self, p: SqlPermission) -> bool {
        self(p)
    }
}

/// [SqlAuthorization] trait object.
pub type SqlPermissions = Arc<dyn SqlAuthorization + Send + Sync + 'static>;

/// The legacy permissions (sans "teams") grant everything if the owner is
/// equal to the caller.
fn owner_permissions(owner: Identity, caller: Identity) -> SqlPermissions {
    let is_owner = owner == caller;
    Arc::new(move |p| match p {
        SqlPermission::Read(access) => match access {
            StAccess::Public => true,
            StAccess::Private => is_owner,
        },
        // No per-table policy: ANDed with `Read(Private)` above, which stays owner-only.
        SqlPermission::ReadPrivateTable(_) => true,
        _ => is_owner,
    })
}

/// Authorization for SQL operations (queries, DML, subscription queries).
#[derive(Clone)]
pub struct AuthCtx {
    caller: Identity,
    permissions: SqlPermissions,
}

impl AuthCtx {
    pub fn new(owner: Identity, caller: Identity) -> Self {
        Self::with_permissions(caller, owner_permissions(owner, caller))
    }

    pub fn with_permissions(caller: Identity, permissions: SqlPermissions) -> Self {
        Self { caller, permissions }
    }

    /// For when the owner == caller
    pub fn for_current(owner: Identity) -> Self {
        Self::new(owner, owner)
    }

    pub fn has_permission(&self, p: SqlPermission) -> bool {
        self.permissions.has_sql_permission(p)
    }

    pub fn has_read_access(&self, table_access: StAccess) -> bool {
        self.has_permission(SqlPermission::Read(table_access))
    }

    /// Read access to the table `name` (its canonical name) with access `access`:
    /// [`Self::has_read_access`], plus the per-table veto
    /// [`SqlPermission::ReadPrivateTable`] for a private table.
    pub fn has_table_read_access(&self, access: StAccess, name: &str) -> bool {
        self.has_read_access(access)
            && (access == StAccess::Public || self.has_permission(SqlPermission::ReadPrivateTable(name.into())))
    }

    pub fn has_write_access(&self) -> bool {
        self.has_permission(SqlPermission::Write)
    }

    pub fn exceed_row_limit(&self) -> bool {
        self.has_permission(SqlPermission::ExceedRowLimit)
    }

    pub fn bypass_rls(&self) -> bool {
        self.has_permission(SqlPermission::BypassRLS)
    }

    pub fn caller(&self) -> Identity {
        self.caller
    }

    /// WARNING: Use this only for simple test were the `auth` don't matter
    pub fn for_testing() -> Self {
        Self::new(Identity::__dummy(), Identity::__dummy())
    }
}

/// An `Identity` for something interacting with the database.
///
/// <!-- TODO: docs for OpenID stuff. -->
///
/// An `Identity` is a 256-bit unsigned integer. These are encoded in various ways.
/// - In JSON, an `Identity` is represented as a hexadecimal number wrapped in a string, `"0x[64 hex characters]"`.
/// - In BSATN, an `Identity` is represented as a LITTLE-ENDIAN number 32 bytes long.
/// - In memory, an `Identity` is stored as a 256-bit number with the endianness of the host system.
///
/// If you are manually converting a hexadecimal string to a byte array like so:
/// ```ignore
/// "0xb0b1b2..."
/// ->
/// [0xb0, 0xb1, 0xb2, ...]
/// ```
/// Make sure you call `Identity::from_be_byte_array` and NOT `Identity::from_byte_array`.
/// The standard way of writing hexadecimal numbers follows a big-endian convention, if you
/// index the characters in written text in increasing order from left to right.
#[derive(Default, Eq, PartialEq, PartialOrd, Ord, Clone, Copy, Hash, Serialize, Deserialize)]
pub struct Identity {
    __identity__: u256,
}

impl_st!([] Identity, AlgebraicType::identity());

#[cfg(feature = "memory-usage")]
impl spacetimedb_memory_usage::MemoryUsage for Identity {}

#[cfg(feature = "metrics_impls")]
impl spacetimedb_metrics::typed_prometheus::AsPrometheusLabel for Identity {
    fn as_prometheus_str(&self) -> impl AsRef<str> + '_ {
        self.to_hex()
    }
}

impl Identity {
    /// The 0x0 `Identity`
    pub const ZERO: Self = Self::from_u256(u256::ZERO);

    /// The 0x1 `Identity`
    pub const ONE: Self = Self::from_u256(u256::ONE);

    /// Create an `Identity` from a LITTLE-ENDIAN byte array.
    ///
    /// If you are parsing an `Identity` from a string, you probably want `from_be_byte_array` instead.
    pub const fn from_byte_array(bytes: [u8; 32]) -> Self {
        // SAFETY: The transmute is an implementation of `u256::from_le_bytes`,
        // but works in a const context.
        Self::from_u256(u256::from_le(unsafe { mem::transmute::<[u8; 32], u256>(bytes) }))
    }

    /// Create an `Identity` from a BIG-ENDIAN byte array.
    ///
    /// This method is the correct choice if you have converted the bytes of a hexadecimal-formatted `Identity`
    /// to a byte array in the following way:
    /// ```ignore
    /// "0xb0b1b2..."
    /// ->
    /// [0xb0, 0xb1, 0xb2, ...]
    /// ```
    pub const fn from_be_byte_array(bytes: [u8; 32]) -> Self {
        // SAFETY: The transmute is an implementation of `u256::from_be_bytes`,
        // but works in a const context.
        Self::from_u256(u256::from_be(unsafe { mem::transmute::<[u8; 32], u256>(bytes) }))
    }

    /// Converts `__identity__: u256` to `Identity`.
    pub const fn from_u256(__identity__: u256) -> Self {
        Self { __identity__ }
    }

    /// Converts this identity to an `u256`.
    pub const fn to_u256(&self) -> u256 {
        self.__identity__
    }

    #[doc(hidden)]
    pub fn __dummy() -> Self {
        Self::ZERO
    }

    /// Derives an identity from a [JWT] `issuer` and a `subject`.
    ///
    /// [JWT]: https://en.wikipedia.org/wiki/JSON_Web_Token
    pub fn from_claims(issuer: &str, subject: &str) -> Self {
        let input = format!("{issuer}|{subject}");
        let first_hash = blake3::hash(input.as_bytes());
        let id_hash = &first_hash.as_bytes()[..26];
        let mut checksum_input = [0u8; 28];
        // TODO: double check this gets the right number...
        checksum_input[2..].copy_from_slice(id_hash);
        checksum_input[0] = 0xc2;
        checksum_input[1] = 0x00;
        let checksum_hash = &blake3::hash(&checksum_input);

        let mut final_bytes = [0u8; 32];
        final_bytes[0] = 0xc2;
        final_bytes[1] = 0x00;
        final_bytes[2..6].copy_from_slice(&checksum_hash.as_bytes()[..4]);
        final_bytes[6..].copy_from_slice(id_hash);

        // We want the leading two bytes of the Identity to be `c200` when formatted.
        // This means that these should be the MOST significant bytes.
        // This corresponds to a BIG-ENDIAN byte order of our buffer above.
        Identity::from_be_byte_array(final_bytes)
    }

    /// Returns this `Identity` as a byte array.
    pub fn to_byte_array(&self) -> [u8; 32] {
        self.__identity__.to_le_bytes()
    }

    /// Convert this `Identity` to a BIG-ENDIAN byte array.
    pub fn to_be_byte_array(&self) -> [u8; 32] {
        self.__identity__.to_be_bytes()
    }

    /// Convert this `Identity` to a hexadecimal string.
    pub fn to_hex(&self) -> HexString<32> {
        spacetimedb_sats::hex::encode(&self.to_be_byte_array())
    }

    /// Extract the first 8 bytes of this `Identity` as if it was stored in BIG-ENDIAN
    /// format. (That is, the most significant bytes.)
    pub fn abbreviate(&self) -> [u8; 8] {
        self.to_be_byte_array()[..8].try_into().unwrap()
    }

    /// Extract the first 16 characters of this `Identity`'s hexadecimal representation.
    pub fn to_abbreviated_hex(&self) -> HexString<8> {
        spacetimedb_sats::hex::encode(&self.abbreviate())
    }

    pub fn from_hex(hex: impl AsRef<[u8]>) -> Result<Self, hex::FromHexError> {
        hex::FromHex::from_hex(hex)
    }
}

impl fmt::Display for Identity {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.pad(&self.to_hex())
    }
}

impl fmt::Debug for Identity {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_tuple("Identity").field(&self.to_hex()).finish()
    }
}

impl hex::FromHex for Identity {
    type Error = hex::FromHexError;

    fn from_hex<T: AsRef<[u8]>>(hex: T) -> Result<Self, Self::Error> {
        from_hex_pad(hex).map(Identity::from_be_byte_array)
    }
}

impl FromStr for Identity {
    type Err = <Self as hex::FromHex>::Error;

    fn from_str(s: &str) -> Result<Self, Self::Err> {
        Self::from_hex(s)
    }
}

impl From<Identity> for AlgebraicValue {
    fn from(value: Identity) -> Self {
        AlgebraicValue::product([value.to_u256().into()])
    }
}

#[cfg(feature = "serde")]
impl serde::Serialize for Identity {
    fn serialize<S: serde::Serializer>(&self, serializer: S) -> Result<S::Ok, S::Error> {
        spacetimedb_sats::ser::serde::serialize_to(&self.to_be_byte_array(), serializer)
    }
}

#[cfg(feature = "serde")]
impl<'de> serde::Deserialize<'de> for Identity {
    fn deserialize<D: serde::Deserializer<'de>>(deserializer: D) -> Result<Self, D::Error> {
        let arr = spacetimedb_sats::de::serde::deserialize_from(deserializer)?;
        Ok(Identity::from_be_byte_array(arr))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use proptest::prelude::*;
    use proptest::string::string_regex;
    use spacetimedb_sats::{de::serde::DeserializeWrapper, ser::serde::SerializeWrapper, GroundSpacetimeType as _};

    /// The per-table veto fails closed and costs public tables nothing.
    #[test]
    fn table_read_veto_fails_closed() {
        use std::sync::atomic::{AtomicUsize, Ordering};

        // A grantor that never answers the veto hides every private table.
        let silent = AuthCtx::with_permissions(Identity::ONE, Arc::new(|p| matches!(p, SqlPermission::Read(_))));
        assert!(silent.has_read_access(StAccess::Private));
        assert!(!silent.has_table_read_access(StAccess::Private, "x"));
        assert!(silent.has_table_read_access(StAccess::Public, "x"));

        // A public table never asks the veto.
        let asked = Arc::new(AtomicUsize::new(0));
        let counter = asked.clone();
        let counting = AuthCtx::with_permissions(
            Identity::ONE,
            Arc::new(move |p| match p {
                SqlPermission::ReadPrivateTable(_) => {
                    counter.fetch_add(1, Ordering::SeqCst);
                    false
                }
                _ => true,
            }),
        );
        assert!(counting.has_table_read_access(StAccess::Public, "x"));
        assert_eq!(asked.load(Ordering::SeqCst), 0);
        assert!(!counting.has_table_read_access(StAccess::Private, "x"));
        assert_eq!(asked.load(Ordering::SeqCst), 1);

        // Legacy owner permissions: the owner reads a private table, a non-owner does not.
        assert!(AuthCtx::for_current(Identity::ZERO).has_table_read_access(StAccess::Private, "x"));
        assert!(!AuthCtx::new(Identity::ZERO, Identity::ONE).has_table_read_access(StAccess::Private, "x"));
    }

    #[test]
    fn identity_is_special() {
        assert!(Identity::get_type().is_special());
    }

    // fork: pins the per-table read access that a temporal read over the websocket
    // checks (`has_read_access(table_access)`), the same check as for a subscription.
    // Reaching PUBLIC history also needs `TemporalRead` (the `temporal:read` scope),
    // and PRIVATE history needs `TemporalReadPrivate`, so this matrix is necessary,
    // not sufficient. If it changes, who can read which table's history silently
    // changes with it.
    #[test]
    fn temporal_gate_read_access_matrix() {
        let owner = Identity::from_be_byte_array([1u8; 32]);
        let stranger = Identity::from_be_byte_array([2u8; 32]);

        let non_collaborator = AuthCtx::new(owner, stranger);
        assert!(
            non_collaborator.has_read_access(StAccess::Public),
            "non-collaborator must be able to temporally read PUBLIC tables"
        );
        assert!(
            !non_collaborator.has_read_access(StAccess::Private),
            "non-collaborator must NOT be able to temporally read PRIVATE tables"
        );

        let owner_ctx = AuthCtx::for_current(owner);
        assert!(owner_ctx.has_read_access(StAccess::Public));
        assert!(
            owner_ctx.has_read_access(StAccess::Private),
            "owner/collaborator must be able to temporally read PRIVATE tables"
        );
    }

    // fork: if an upstream merge drops `SqlPermission::TemporalRead`
    // or the `_ => is_owner` arm of `owner_permissions`, this fails.
    #[test]
    fn temporal_read_permission_is_owner_only_by_default() {
        let owner = Identity::from_be_byte_array([1u8; 32]);
        let stranger = Identity::from_be_byte_array([2u8; 32]);

        assert!(
            AuthCtx::for_current(owner).has_permission(SqlPermission::TemporalRead),
            "the database owner must hold TemporalRead"
        );
        assert!(
            !AuthCtx::new(owner, stranger).has_permission(SqlPermission::TemporalRead),
            "a non-owner without a `temporal:read` claim must NOT hold TemporalRead"
        );
        assert!(
            AuthCtx::for_current(owner).has_permission(SqlPermission::TemporalReadPrivate),
            "the database owner must hold TemporalReadPrivate"
        );
        assert!(
            !AuthCtx::new(owner, stranger).has_permission(SqlPermission::TemporalReadPrivate),
            "a non-owner without a `temporal:admin` claim must NOT hold TemporalReadPrivate"
        );
    }

    #[test]
    fn identity_json_serialization_big_endian() {
        let id = Identity::from_be_byte_array([
            0xff, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27,
            28, 29, 30, 31,
        ]);

        let hex = id.to_hex();
        assert!(
            hex.as_str().starts_with("ff01"),
            "expected {hex:?} to start with \"ff01\""
        );

        let json1 = serde_json::to_string(&id).unwrap();
        let json2 = serde_json::to_string(SerializeWrapper::from_ref(&id)).unwrap();

        assert!(
            json1.contains(hex.as_str()),
            "expected {json1} to contain {hex} but it didn't"
        );
        assert!(
            json2.contains(hex.as_str()),
            "expected {json2} to contain {hex} but it didn't"
        );
    }

    /// Make sure the checksum is valid.
    fn validate_checksum(id: &[u8; 32]) -> bool {
        let checksum_input = &id[6..];
        let mut checksum_input_with_prefix = [0u8; 28];
        checksum_input_with_prefix[2..].copy_from_slice(checksum_input);
        checksum_input_with_prefix[0] = 0xc2;
        checksum_input_with_prefix[1] = 0x00;
        let checksum_hash = &blake3::hash(&checksum_input_with_prefix);
        checksum_hash.as_bytes()[0..4] == id[2..6]
    }

    proptest! {
        #[test]
        fn identity_conversions(w0: u128, w1: u128) {
            let v = Identity::from_u256(u256::from_words(w0, w1));

            prop_assert_eq!(Identity::from_byte_array(v.to_byte_array()), v);
            prop_assert_eq!(Identity::from_be_byte_array(v.to_be_byte_array()), v);
            prop_assert_eq!(Identity::from_hex(v.to_hex()).unwrap(), v);

            let de1: Identity = serde_json::from_str(&serde_json::to_string(&v).unwrap()).unwrap();
            prop_assert_eq!(de1, v);
            let DeserializeWrapper(de2): DeserializeWrapper<Identity> = serde_json::from_str(&serde_json::to_string(SerializeWrapper::from_ref(&v)).unwrap()).unwrap();
            prop_assert_eq!(de2, v);
        }

        #[test]
        fn from_claims_formats_correctly(s1 in string_regex(r".{3,5}").unwrap(), s2 in string_regex(r".{3,5}").unwrap()) {
            let id = Identity::from_claims(&s1, &s2);
            prop_assert!(id.to_hex().starts_with("c200"));
            prop_assert!(validate_checksum(&id.to_be_byte_array()));
        }
    }
}
